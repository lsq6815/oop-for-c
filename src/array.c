#include "oop_internal.h"
#include <stdlib.h>
#include <string.h>

/* Array internal data (private to this module). */
struct oop_array {
    struct oop_object base;
    id *items;
    size_t count;
    size_t capacity;
};

static struct oop_array *as_array(id a, const char *where) {
    if (!oop_is_kind_of(a, Array)) {
        oop_fatal("%s: receiver is not an Array", where);
    }
    return (struct oop_array *)a;
}

static void reserve(struct oop_array *a, size_t need) {
    if (need <= a->capacity) return;
    size_t cap = a->capacity == 0 ? 8 : a->capacity;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) {
            cap = need;
            break;
        }
        cap *= 2;
    }
    id *grown = realloc(a->items, cap * sizeof(id));
    if (!grown) oop_fatal("out of memory growing array buffer");
    a->items = grown;
    a->capacity = cap;
}

static id array_init(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_array *a = as_array(self, "init");
    oop_retain_raw(self);
    id *old_items = a->items;
    size_t old_count = a->count;
    a->items = NULL;
    a->count = 0;
    a->capacity = 0;
    for (size_t i = 0; i < old_count; i++) {
        oop_release_raw(old_items[i]);
    }
    free(old_items);
    oop_release_raw(self);
    return self;
}

static id array_count(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_array *a = as_array(self, "count");
    return oop_autorelease_return(box_ullong((unsigned long long)a->count));
}

static id array_object_at_index(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_array *a = as_array(self, "objectAtIndex:");
    size_t idx = oop_number_to_index(args[0]);
    if (idx >= a->count) oop_fatal("objectAtIndex: index out of range");
    return a->items[idx];
}

static id array_add_object(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_array *a = as_array(self, "addObject:");
    id obj = args[0];
    if (obj == nil) oop_fatal("addObject: nil object");
    if (a->count == SIZE_MAX) oop_fatal("addObject: count overflow");
    reserve(a, a->count + 1);
    oop_retain_raw(obj);
    a->items[a->count++] = obj;
    return nil;
}

static id array_replace_object_at_index(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_array *a = as_array(self, "replaceObjectAtIndex:withObject:");
    size_t idx = oop_number_to_index(args[0]);
    if (idx >= a->count) oop_fatal("replaceObjectAtIndex:withObject: index out of range");
    id replacement = args[1];
    if (replacement == nil) oop_fatal("replaceObjectAtIndex:withObject: nil object");
    oop_retain_raw(replacement);
    id old = a->items[idx];
    a->items[idx] = replacement;
    oop_release_raw(old);
    return nil;
}

static id array_remove_object_at_index(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_array *a = as_array(self, "removeObjectAtIndex:");
    size_t idx = oop_number_to_index(args[0]);
    if (idx >= a->count) oop_fatal("removeObjectAtIndex: index out of range");
    id old = a->items[idx];
    if (idx + 1 < a->count) {
        memmove(&a->items[idx], &a->items[idx + 1], (a->count - idx - 1) * sizeof(id));
    }
    a->count--;
    oop_release_raw(old);
    return nil;
}

static id array_remove_all_objects(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_array *a = as_array(self, "removeAllObjects");
    /* Keep self alive while element deallocs run; detach first so a reentrant
       call sees an empty array and cannot release the same element twice. */
    oop_retain_raw(self);
    id *old_items = a->items;
    size_t old_count = a->count;
    a->items = NULL;
    a->count = 0;
    a->capacity = 0;
    for (size_t i = 0; i < old_count; i++) {
        oop_release_raw(old_items[i]);
    }
    free(old_items);
    oop_release_raw(self);
    return nil;
}

/* Copies the current element list into a fresh C array, taking a +1 retain
   on every element. No user callbacks run here, so the source array cannot
   mutate during the copy. Callers iterate only the snapshot and release it
   with release_snapshot() once all element callbacks have finished. */
static id *snapshot_items(struct oop_array *a, size_t *out_n) {
    size_t n = a->count;
    *out_n = n;
    if (n == 0) return NULL;
    id *snap = malloc(n * sizeof(id));
    if (!snap) oop_fatal("out of memory snapshotting array");
    for (size_t i = 0; i < n; i++) {
        snap[i] = a->items[i];
        oop_retain_raw(snap[i]);
    }
    return snap;
}

static void release_snapshot(id *snap, size_t n) {
    if (!snap) return;
    for (size_t i = 0; i < n; i++) {
        oop_release_raw(snap[i]);
    }
    free(snap);
}

static id array_contains_object(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_array *a = as_array(self, "containsObject:");
    id target = args[0];
    if (target == nil) oop_fatal("containsObject: nil object");
    oop_retain_raw(self);
    oop_retain_raw(target);
    size_t n;
    id *snap = snapshot_items(a, &n);
    bool found = false;
    for (size_t i = 0; i < n; i++) {
        if (unbox_bool(send(snap[i], sel("isEqual:"), target))) {
            found = true;
            break;
        }
    }
    id result = oop_autorelease_return(box_bool(found));
    release_snapshot(snap, n);
    oop_release_raw(target);
    oop_release_raw(self);
    return result;
}

static id array_is_equal(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_array *a = as_array(self, "isEqual:");
    id other = args[0];
    if (other == nil || !oop_is_kind_of(other, Array)) {
        return oop_autorelease_return(box_bool(false));
    }
    if (self == other) {
        return oop_autorelease_return(box_bool(true));
    }
    struct oop_array *b = (struct oop_array *)other;
    oop_retain_raw(self);
    oop_retain_raw(other);
    size_t na, nb;
    id *snap_a = snapshot_items(a, &na);
    id *snap_b = snapshot_items(b, &nb);
    bool equal = (na == nb);
    for (size_t i = 0; equal && i < na; i++) {
        if (!unbox_bool(send(snap_a[i], sel("isEqual:"), snap_b[i]))) {
            equal = false;
        }
    }
    id result = oop_autorelease_return(box_bool(equal));
    release_snapshot(snap_a, na);
    release_snapshot(snap_b, nb);
    oop_release_raw(other);
    oop_release_raw(self);
    return result;
}

static id array_hash(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_array *a = as_array(self, "hash");
    oop_retain_raw(self);
    size_t n;
    id *snap = snapshot_items(a, &n);
    uint64_t h = (uint64_t)n;
    for (size_t i = 0; i < n; i++) {
        uint64_t elem_hash = (uint64_t)unbox_ullong(send(snap[i], sel("hash")));
        h = h * 31u + elem_hash;
    }
    id result = oop_autorelease_return(box_ullong((unsigned long long)h));
    release_snapshot(snap, n);
    oop_release_raw(self);
    return result;
}

/* Appends a C string literal to a mutable String via a temporary +1 String. */
static void append_cstr(id str, const char *cstr) {
    id tmp = string_from_cstr(cstr);
    send(str, sel("appendString:"), tmp);
    oop_release_raw(tmp);
}

static id array_description(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_array *a = as_array(self, "description");
    oop_retain_raw(self);
    size_t n;
    id *snap = snapshot_items(a, &n);
    id result = send(send(String, sel("alloc")), sel("init"));
    append_cstr(result, "[");
    for (size_t i = 0; i < n; i++) {
        if (i > 0) append_cstr(result, ", ");
        id desc = send(snap[i], sel("description"));
        send(result, sel("appendString:"), desc);
    }
    append_cstr(result, "]");
    id autoreleased = oop_autorelease_return(result);
    release_snapshot(snap, n);
    oop_release_raw(self);
    return autoreleased;
}

static id array_copy(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_array *a = as_array(self, "copy");
    id result = send(send(Array, sel("alloc")), sel("init"));
    for (size_t i = 0; i < a->count; i++) {
        send(result, sel("addObject:"), a->items[i]);
    }
    return result;
}

static id array_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    struct oop_array *a = (struct oop_array *)self;
    id *old_items = a->items;
    size_t old_count = a->count;
    a->items = NULL;
    a->count = 0;
    a->capacity = 0;
    for (size_t i = 0; i < old_count; i++) {
        oop_release_raw(old_items[i]);
    }
    free(old_items);
    return sendSuper(self, cmd, sel("dealloc"));
}

void oop_array_install(void) {
    ((struct oop_class *)Array)->instance_size = sizeof(struct oop_array);
    class_addMethod(Array, sel("init"), array_init, OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("count"), array_count, OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("objectAtIndex:"), array_object_at_index, OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("addObject:"), array_add_object, OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("replaceObjectAtIndex:withObject:"), array_replace_object_at_index,
                    OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("removeObjectAtIndex:"), array_remove_object_at_index,
                    OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("removeAllObjects"), array_remove_all_objects, OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("containsObject:"), array_contains_object, OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("isEqual:"), array_is_equal, OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("hash"), array_hash, OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("description"), array_description, OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("copy"), array_copy, OOP_OWNERSHIP_AUTO);
    class_addMethod(Array, sel("dealloc"), array_dealloc, OOP_OWNERSHIP_AUTO);
    oop_finalize_builtin(Array);
}
