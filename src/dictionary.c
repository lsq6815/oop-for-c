#include "oop_internal.h"
#include <stdlib.h>
#include <string.h>

/* Dictionary internal data (private to this module). */
enum oop_dict_state {
    OOP_DICT_EMPTY = 0,
    OOP_DICT_FULL = 1,
    OOP_DICT_TOMBSTONE = 2
};

struct oop_dict_entry {
    uint64_t hash;
    id key;
    id value;
    unsigned char state;
};

struct oop_dictionary {
    struct oop_object base;
    struct oop_dict_entry *entries;
    size_t capacity;
    size_t count;
    size_t tombs;
};

static struct oop_dictionary *as_dictionary(id d, const char *where) {
    if (!oop_is_kind_of(d, Dictionary)) {
        oop_fatal("%s: receiver is not a Dictionary", where);
    }
    return (struct oop_dictionary *)d;
}

static uint64_t dict_key_hash(id key) {
    return (uint64_t)unbox_ullong(send(key, sel("hash")));
}

static int dict_key_equal(id existingKey, id key, uint64_t hash, uint64_t existingHash) {
    if (hash != existingHash) return 0;
    return unbox_bool(send(existingKey, sel("isEqual:"), key)) != 0;
}

/* Rebuild into a table of new_cap buckets, keeping only FULL entries. */
static void dict_rebuild(struct oop_dictionary *d, size_t new_cap) {
    struct oop_dict_entry *fresh = calloc(new_cap, sizeof(*fresh));
    if (!fresh) oop_fatal("out of memory growing dictionary");
    size_t mask = new_cap - 1;
    for (size_t i = 0; i < d->capacity; i++) {
        struct oop_dict_entry *e = &d->entries[i];
        if (e->state != OOP_DICT_FULL) continue;
        size_t idx = (size_t)e->hash & mask;
        while (fresh[idx].state == OOP_DICT_FULL) {
            idx = (idx + 1) & mask;
        }
        fresh[idx] = *e;
    }
    free(d->entries);
    d->entries = fresh;
    d->capacity = new_cap;
    d->tombs = 0;
}

static void dict_ensure_capacity(struct oop_dictionary *d) {
    if (d->capacity == 0) {
        dict_rebuild(d, 8);
        return;
    }
    size_t used = d->count + d->tombs;
    if ((used + 1) * 4 < d->capacity * 3) return;
    size_t new_cap = d->capacity;
    if ((d->count + 1) * 4 >= d->capacity * 3) {
        if (new_cap > SIZE_MAX / 2) oop_fatal("dictionary: capacity overflow");
        new_cap *= 2;
    }
    dict_rebuild(d, new_cap);
}

/* Finds a FULL entry matching hash/key, or returns NULL. */
static struct oop_dict_entry *dict_find(struct oop_dictionary *d, id key, uint64_t hash) {
    if (d->capacity == 0) return NULL;
    size_t mask = d->capacity - 1;
    size_t idx = (size_t)hash & mask;
    for (size_t probe = 0; probe < d->capacity; probe++) {
        struct oop_dict_entry *e = &d->entries[idx];
        if (e->state == OOP_DICT_EMPTY) return NULL;
        if (e->state == OOP_DICT_FULL && dict_key_equal(e->key, key, hash, e->hash)) {
            return e;
        }
        idx = (idx + 1) & mask;
    }
    return NULL;
}

/* Detaches the whole table so reentrant dictionary access sees an empty table. */
static void dict_detach(struct oop_dictionary *d,
                        struct oop_dict_entry **out_entries,
                        size_t *out_capacity) {
    *out_entries = d->entries;
    *out_capacity = d->capacity;
    d->entries = NULL;
    d->capacity = 0;
    d->count = 0;
    d->tombs = 0;
}

/* Releases all FULL entries in a detached snapshot and frees its buffer. */
static void dict_discard_snapshot(struct oop_dict_entry *entries, size_t capacity) {
    for (size_t i = 0; i < capacity; i++) {
        struct oop_dict_entry *e = &entries[i];
        if (e->state == OOP_DICT_FULL) {
            id key = e->key;
            id value = e->value;
            e->key = nil;
            e->value = nil;
            e->state = OOP_DICT_EMPTY;
            e->hash = 0;
            oop_release_raw(key);
            oop_release_raw(value);
        }
    }
    free(entries);
}

static id dictionary_init(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "init");
    oop_retain_raw(self);
    struct oop_dict_entry *old_entries = NULL;
    size_t old_capacity = 0;
    dict_detach(d, &old_entries, &old_capacity);
    dict_discard_snapshot(old_entries, old_capacity);
    oop_release_raw(self);
    return self;
}

static id dictionary_count(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "count");
    return oop_autorelease_return(box_ullong((unsigned long long)d->count));
}

static id dictionary_object_for_key(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "objectForKey:");
    id key = args[0];
    if (key == nil) return nil;
    uint64_t hash = dict_key_hash(key);
    struct oop_dict_entry *e = dict_find(d, key, hash);
    return e != NULL ? e->value : nil;
}

static id dictionary_set_object_for_key(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "setObject:forKey:");
    id value = args[0];
    id key = args[1];
    if (value == nil) oop_fatal("setObject:forKey: nil value");
    if (key == nil) oop_fatal("setObject:forKey: nil key");
    uint64_t hash = dict_key_hash(key);
    dict_ensure_capacity(d);
    size_t mask = d->capacity - 1;
    size_t idx = (size_t)hash & mask;
    size_t first_tomb = SIZE_MAX;
    for (size_t probe = 0; probe < d->capacity; probe++) {
        struct oop_dict_entry *e = &d->entries[idx];
        if (e->state == OOP_DICT_FULL) {
            if (dict_key_equal(e->key, key, hash, e->hash)) {
                /* Retain the new value before releasing the old one so
                   setting the same object twice is safe. Keep the original key. */
                id old = e->value;
                oop_retain_raw(value);
                e->value = value;
                oop_release_raw(old);
                return nil;
            }
        } else if (e->state == OOP_DICT_TOMBSTONE) {
            if (first_tomb == SIZE_MAX) first_tomb = idx;
        } else {
            /* EMPTY: key not present. */
            id newKey = send(key, sel("copy"));
            if (newKey == nil) oop_fatal("setObject:forKey: key copy returned nil");
            oop_retain_raw(value);
            size_t target = first_tomb != SIZE_MAX ? first_tomb : idx;
            struct oop_dict_entry *slot = &d->entries[target];
            slot->hash = hash;
            slot->key = newKey;
            slot->value = value;
            slot->state = OOP_DICT_FULL;
            if (first_tomb != SIZE_MAX) d->tombs--;
            d->count++;
            return nil;
        }
        idx = (idx + 1) & mask;
    }
    oop_fatal("setObject:forKey: dictionary table full");
}

static id dictionary_remove_object_for_key(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "removeObjectForKey:");
    id key = args[0];
    if (key == nil) return nil;
    uint64_t hash = dict_key_hash(key);
    struct oop_dict_entry *e = dict_find(d, key, hash);
    if (e == NULL) return nil;
    id old_key = e->key;
    id old_value = e->value;
    e->key = nil;
    e->value = nil;
    e->hash = 0;
    e->state = OOP_DICT_TOMBSTONE;
    d->count--;
    d->tombs++;
    oop_release_raw(old_key);
    oop_release_raw(old_value);
    return nil;
}

static id dictionary_remove_all_objects(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "removeAllObjects");
    /* Keep self alive while keys/values deallocate; detach first so reentrant
       operations see an empty dictionary. */
    oop_retain_raw(self);
    struct oop_dict_entry *old_entries = NULL;
    size_t old_capacity = 0;
    dict_detach(d, &old_entries, &old_capacity);
    dict_discard_snapshot(old_entries, old_capacity);
    oop_release_raw(self);
    return nil;
}

static id dictionary_all_keys(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "allKeys");
    id result = send(send(Array, sel("alloc")), sel("init"));
    for (size_t i = 0; i < d->capacity; i++) {
        struct oop_dict_entry *e = &d->entries[i];
        if (e->state == OOP_DICT_FULL) {
            send(result, sel("addObject:"), e->key);
        }
    }
    return oop_autorelease_return(result);
}

static id dictionary_is_equal(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "isEqual:");
    id other = args[0];
    if (other == nil || !oop_is_kind_of(other, Dictionary)) {
        return oop_autorelease_return(box_bool(false));
    }
    struct oop_dictionary *o = (struct oop_dictionary *)other;
    if (d->count != o->count) {
        return oop_autorelease_return(box_bool(false));
    }
    for (size_t i = 0; i < d->capacity; i++) {
        struct oop_dict_entry *e = &d->entries[i];
        if (e->state != OOP_DICT_FULL) continue;
        id other_value = send(other, sel("objectForKey:"), e->key);
        if (other_value == nil) {
            return oop_autorelease_return(box_bool(false));
        }
        if (!unbox_bool(send(e->value, sel("isEqual:"), other_value))) {
            return oop_autorelease_return(box_bool(false));
        }
    }
    return oop_autorelease_return(box_bool(true));
}

static id dictionary_hash(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "hash");
    uint64_t h = 0;
    for (size_t i = 0; i < d->capacity; i++) {
        struct oop_dict_entry *e = &d->entries[i];
        if (e->state != OOP_DICT_FULL) continue;
        uint64_t value_hash = (uint64_t)unbox_ullong(send(e->value, sel("hash")));
        uint64_t combined = h ^ oop_hash_u64(e->hash +
            0x9e3779b97f4a7c15ULL * (value_hash + 1));
        h = combined;
    }
    return oop_autorelease_return(box_ullong((unsigned long long)h));
}

/* Appends a C string literal to a mutable String via a temporary +1 String. */
static void append_cstr(id str, const char *cstr) {
    id tmp = string_from_cstr(cstr);
    send(str, sel("appendString:"), tmp);
    oop_release_raw(tmp);
}

static id dictionary_description(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "description");
    id result = send(send(String, sel("alloc")), sel("init"));
    append_cstr(result, "{ ");
    for (size_t i = 0; i < d->capacity; i++) {
        struct oop_dict_entry *e = &d->entries[i];
        if (e->state != OOP_DICT_FULL) continue;
        id key_desc = send(e->key, sel("description"));
        send(result, sel("appendString:"), key_desc);
        append_cstr(result, " = ");
        id value_desc = send(e->value, sel("description"));
        send(result, sel("appendString:"), value_desc);
        append_cstr(result, "; ");
    }
    append_cstr(result, "}");
    return oop_autorelease_return(result);
}

static id dictionary_copy(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "copy");
    id result = send(send(Dictionary, sel("alloc")), sel("init"));
    for (size_t i = 0; i < d->capacity; i++) {
        struct oop_dict_entry *e = &d->entries[i];
        if (e->state != OOP_DICT_FULL) continue;
        send(result, sel("setObject:forKey:"), e->value, e->key);
    }
    return result;
}

static id dictionary_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    struct oop_dictionary *d = (struct oop_dictionary *)self;
    struct oop_dict_entry *old_entries = NULL;
    size_t old_capacity = 0;
    dict_detach(d, &old_entries, &old_capacity);
    dict_discard_snapshot(old_entries, old_capacity);
    return sendSuper(self, _cmd, sel("dealloc"));
}

void oop_dictionary_install(void) {
    ((struct oop_class *)Dictionary)->instance_size = sizeof(struct oop_dictionary);
    class_addMethod(Dictionary, sel("init"), dictionary_init, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("count"), dictionary_count, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("objectForKey:"), dictionary_object_for_key, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("setObject:forKey:"), dictionary_set_object_for_key, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("removeObjectForKey:"), dictionary_remove_object_for_key,
                    OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("removeAllObjects"), dictionary_remove_all_objects,
                    OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("allKeys"), dictionary_all_keys, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("isEqual:"), dictionary_is_equal, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("hash"), dictionary_hash, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("description"), dictionary_description, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("copy"), dictionary_copy, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("dealloc"), dictionary_dealloc, OOP_OWNERSHIP_AUTO);
    oop_finalize_builtin(Dictionary);
}
