#include "oop_internal.h"
#include <stdlib.h>
#include <string.h>

/* Dictionary internal data (private to this module). */
enum oop_dict_state { OOP_DICT_EMPTY = 0, OOP_DICT_FULL = 1, OOP_DICT_TOMBSTONE = 2 };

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
    uint64_t version;
};

/* A retained snapshot of the live entries, used by read-only methods that
   invoke user callbacks so reentrant mutation cannot invalidate their view. */
struct oop_dict_snap_entry {
    id key;
    id value;
    uint64_t hash;
};

struct oop_dict_snap {
    struct oop_dict_snap_entry *items;
    size_t count;
};

static struct oop_dictionary *as_dictionary(id d, const char *where) {
    if (!oop_is_kind_of(d, Dictionary)) {
        oop_fatal("%s: receiver is not a Dictionary", where);
    }
    return (struct oop_dictionary *)d;
}

/* Copies all FULL entries out of the table while retaining every key and value.
   Runs no user callbacks, so the live table stays stable during the copy. */
static void dict_snapshot_take(struct oop_dictionary *d, struct oop_dict_snap *out) {
    out->items = NULL;
    out->count = 0;
    size_t n = d->count;
    if (n == 0) return;
    struct oop_dict_snap_entry *items = malloc(n * sizeof(*items));
    if (!items) oop_fatal("out of memory snapshotting dictionary");
    size_t j = 0;
    for (size_t i = 0; i < d->capacity && j < n; i++) {
        struct oop_dict_entry *e = &d->entries[i];
        if (e->state != OOP_DICT_FULL) continue;
        items[j].key = e->key;
        items[j].value = e->value;
        items[j].hash = e->hash;
        oop_retain_raw(e->key);
        oop_retain_raw(e->value);
        j++;
    }
    out->items = items;
    out->count = j;
}

static void dict_snapshot_release(struct oop_dict_snap *s) {
    if (s->items != NULL) {
        for (size_t i = 0; i < s->count; i++) {
            id key = s->items[i].key;
            id value = s->items[i].value;
            s->items[i].key = nil;
            s->items[i].value = nil;
            oop_release_raw(key);
            oop_release_raw(value);
        }
        free(s->items);
    }
    s->items = NULL;
    s->count = 0;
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
    d->version++;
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

/* Hashing invokes a user callback; callers must hold a temporary raw retain on
   key and self. Any table mutation during the callback is a hard error. */
static uint64_t dict_key_hash(struct oop_dictionary *d, id key) {
    uint64_t version = d->version;
    uint64_t hash = (uint64_t)unbox_ullong(send(key, sel("hash")));
    if (d->version != version) oop_fatal("dictionary mutated during key callback");
    return hash;
}

/* Probes the live table for key. Returns the matching FULL entry or NULL; when
   returning NULL and insert_target is non-NULL, stores the slot to insert into.
   Every user -isEqual: callback is bracketed by temporary retains and a version
   check; a reentrant mutation aborts fail-fast instead of using stale storage. */
static struct oop_dict_entry *dict_probe(struct oop_dictionary *d, id key, uint64_t hash,
                                         size_t *insert_target) {
    if (insert_target != NULL) *insert_target = SIZE_MAX;
    if (d->capacity == 0) return NULL;
    size_t mask = d->capacity - 1;
    size_t idx = (size_t)hash & mask;
    size_t first_tomb = SIZE_MAX;
    for (size_t probe = 0; probe < d->capacity; probe++) {
        struct oop_dict_entry *e = &d->entries[idx];
        if (e->state == OOP_DICT_FULL) {
            if (e->hash == hash) {
                id existing_key = e->key;
                oop_retain_raw(existing_key);
                oop_retain_raw(key);
                uint64_t version = d->version;
                int equal = unbox_bool(send(existing_key, sel("isEqual:"), key)) != 0;
                if (d->version != version) {
                    oop_fatal("dictionary mutated during key callback");
                }
                oop_release_raw(existing_key);
                oop_release_raw(key);
                if (equal) return e;
            }
        } else if (e->state == OOP_DICT_TOMBSTONE) {
            if (first_tomb == SIZE_MAX) first_tomb = idx;
        } else {
            if (insert_target != NULL) {
                *insert_target = first_tomb != SIZE_MAX ? first_tomb : idx;
            }
            return NULL;
        }
        idx = (idx + 1) & mask;
    }
    if (insert_target != NULL) *insert_target = first_tomb;
    return NULL;
}

/* Detaches the whole table so reentrant dictionary access sees an empty table. */
static void dict_detach(struct oop_dictionary *d, struct oop_dict_entry **out_entries,
                        size_t *out_capacity) {
    *out_entries = d->entries;
    *out_capacity = d->capacity;
    d->entries = NULL;
    d->capacity = 0;
    d->count = 0;
    d->tombs = 0;
    d->version++;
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

static id dictionary_init(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "init");
    oop_retain_raw(self);
    struct oop_dict_entry *old_entries = NULL;
    size_t old_capacity = 0;
    dict_detach(d, &old_entries, &old_capacity);
    dict_discard_snapshot(old_entries, old_capacity);
    oop_release_raw(self);
    return self;
}

static id dictionary_count(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "count");
    return oop_autorelease_return(box_ullong((unsigned long long)d->count));
}

static id dictionary_object_for_key(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "objectForKey:");
    id key = args[0];
    if (key == nil) return nil;
    oop_retain_raw(self);
    oop_retain_raw(key);
    uint64_t hash = dict_key_hash(d, key);
    struct oop_dict_entry *e = dict_probe(d, key, hash, NULL);
    id result = e != NULL ? e->value : nil;
    oop_release_raw(key);
    oop_release_raw(self);
    return result;
}

static id dictionary_set_object_for_key(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "setObject:forKey:");
    id value = args[0];
    id key = args[1];
    if (value == nil) oop_fatal("setObject:forKey: nil value");
    if (key == nil) oop_fatal("setObject:forKey: nil key");
    oop_retain_raw(self);
    oop_retain_raw(key);
    uint64_t hash = dict_key_hash(d, key);
    dict_ensure_capacity(d);
    size_t target = SIZE_MAX;
    struct oop_dict_entry *e = dict_probe(d, key, hash, &target);
    if (e != NULL) {
        /* Retain the new value before releasing the old one so setting the same
           object twice is safe. Keep the original key. The version bump happens
           before releasing the old value because its dealloc may reenter. */
        id old = e->value;
        oop_retain_raw(value);
        e->value = value;
        d->version++;
        oop_release_raw(old);
        oop_release_raw(key);
        oop_release_raw(self);
        return nil;
    }
    if (target >= d->capacity) {
        oop_fatal("setObject:forKey: dictionary table full");
    }
    uint64_t version = d->version;
    id new_key = send(key, sel("copy"));
    if (d->version != version) oop_fatal("dictionary mutated during key callback");
    if (new_key == nil) oop_fatal("setObject:forKey: key copy returned nil");
    oop_retain_raw(value);
    struct oop_dict_entry *slot = &d->entries[target];
    int was_tombstone = slot->state == OOP_DICT_TOMBSTONE;
    slot->hash = hash;
    slot->key = new_key;
    slot->value = value;
    slot->state = OOP_DICT_FULL;
    if (was_tombstone) d->tombs--;
    d->count++;
    d->version++;
    /* No user callbacks or live-table accesses after the insertion completes. */
    oop_release_raw(key);
    oop_release_raw(self);
    return nil;
}

static id dictionary_remove_object_for_key(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "removeObjectForKey:");
    id key = args[0];
    if (key == nil) return nil;
    oop_retain_raw(self);
    oop_retain_raw(key);
    uint64_t hash = dict_key_hash(d, key);
    struct oop_dict_entry *e = dict_probe(d, key, hash, NULL);
    if (e == NULL) {
        oop_release_raw(key);
        oop_release_raw(self);
        return nil;
    }
    id old_key = e->key;
    id old_value = e->value;
    e->key = nil;
    e->value = nil;
    e->hash = 0;
    e->state = OOP_DICT_TOMBSTONE;
    d->count--;
    d->tombs++;
    /* Update the table and bump the version before releasing, because the
       key/value dealloc may reenter the dictionary. */
    d->version++;
    oop_release_raw(old_key);
    oop_release_raw(old_value);
    oop_release_raw(key);
    oop_release_raw(self);
    return nil;
}

static id dictionary_remove_all_objects(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "removeAllObjects");
    /* Keep self alive while keys/values deallocate; detach first so reentrant
       operations see an empty dictionary and cannot release the same entry twice. */
    oop_retain_raw(self);
    struct oop_dict_entry *old_entries = NULL;
    size_t old_capacity = 0;
    dict_detach(d, &old_entries, &old_capacity);
    dict_discard_snapshot(old_entries, old_capacity);
    oop_release_raw(self);
    return nil;
}

static id dictionary_all_keys(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "allKeys");
    oop_retain_raw(self);
    id result = send(send(Array, sel("alloc")), sel("init"));
    /* Array addObject: only retains; no user callbacks run during this loop. */
    for (size_t i = 0; i < d->capacity; i++) {
        struct oop_dict_entry *e = &d->entries[i];
        if (e->state == OOP_DICT_FULL) {
            (void)send(result, sel("addObject:"), e->key);
        }
    }
    oop_release_raw(self);
    return oop_autorelease_return(result);
}

static id dictionary_is_equal(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "isEqual:");
    id other = args[0];
    if (other == nil || !oop_is_kind_of(other, Dictionary)) {
        return oop_autorelease_return(box_bool(false));
    }
    if (self == other) {
        return oop_autorelease_return(box_bool(true));
    }
    struct oop_dictionary *o = (struct oop_dictionary *)other;
    struct oop_dict_snap a;
    struct oop_dict_snap b;
    dict_snapshot_take(d, &a);
    dict_snapshot_take(o, &b);
    int equal = 1;
    if (a.count != b.count) {
        equal = 0;
    } else {
        for (size_t i = 0; i < a.count && equal; i++) {
            const struct oop_dict_snap_entry *ea = &a.items[i];
            uint64_t key_hash = (uint64_t)unbox_ullong(send(ea->key, sel("hash")));
            int found = 0;
            for (size_t j = 0; j < b.count; j++) {
                const struct oop_dict_snap_entry *eb = &b.items[j];
                if (eb->hash != key_hash) continue;
                if (!unbox_bool(send(eb->key, sel("isEqual:"), ea->key))) continue;
                found = 1;
                if (!unbox_bool(send(ea->value, sel("isEqual:"), eb->value))) {
                    equal = 0;
                }
                break;
            }
            if (!found) equal = 0;
        }
    }
    /* All callbacks ran on retained snapshot objects; live tables were never
       dereferenced after callbacks began. */
    dict_snapshot_release(&a);
    dict_snapshot_release(&b);
    return oop_autorelease_return(box_bool(equal != 0));
}

static id dictionary_hash(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "hash");
    struct oop_dict_snap snap;
    dict_snapshot_take(d, &snap);
    uint64_t h = 0;
    for (size_t i = 0; i < snap.count; i++) {
        uint64_t value_hash = (uint64_t)unbox_ullong(send(snap.items[i].value, sel("hash")));
        uint64_t combined =
            h ^ oop_hash_u64(snap.items[i].hash + 0x9e3779b97f4a7c15ULL * (value_hash + 1));
        h = combined;
    }
    dict_snapshot_release(&snap);
    return oop_autorelease_return(box_ullong((unsigned long long)h));
}

/* Appends a C string literal to a mutable String via a temporary +1 String. */
static void append_cstr(id str, const char *cstr) {
    id tmp = string_from_cstr(cstr);
    send(str, sel("appendString:"), tmp);
    oop_release_raw(tmp);
}

static id dictionary_description(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "description");
    struct oop_dict_snap snap;
    dict_snapshot_take(d, &snap);
    id result = send(send(String, sel("alloc")), sel("init"));
    append_cstr(result, "{ ");
    for (size_t i = 0; i < snap.count; i++) {
        id key_desc = send(snap.items[i].key, sel("description"));
        (void)send(result, sel("appendString:"), key_desc);
        append_cstr(result, " = ");
        id value_desc = send(snap.items[i].value, sel("description"));
        (void)send(result, sel("appendString:"), value_desc);
        append_cstr(result, "; ");
    }
    append_cstr(result, "}");
    dict_snapshot_release(&snap);
    return oop_autorelease_return(result);
}

static id dictionary_copy(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    struct oop_dictionary *d = as_dictionary(self, "copy");
    struct oop_dict_snap snap;
    dict_snapshot_take(d, &snap);
    id result = send(send(Dictionary, sel("alloc")), sel("init"));
    for (size_t i = 0; i < snap.count; i++) {
        (void)send(result, sel("setObject:forKey:"), snap.items[i].value, snap.items[i].key);
    }
    dict_snapshot_release(&snap);
    return result;
}

static id dictionary_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    struct oop_dictionary *d = (struct oop_dictionary *)self;
    struct oop_dict_entry *old_entries = NULL;
    size_t old_capacity = 0;
    dict_detach(d, &old_entries, &old_capacity);
    dict_discard_snapshot(old_entries, old_capacity);
    return sendSuper(self, cmd, sel("dealloc"));
}

void oop_dictionary_install(void) {
    ((struct oop_class *)Dictionary)->instance_size = sizeof(struct oop_dictionary);
    class_addMethod(Dictionary, sel("init"), dictionary_init, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("count"), dictionary_count, OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("objectForKey:"), dictionary_object_for_key,
                    OOP_OWNERSHIP_AUTO);
    class_addMethod(Dictionary, sel("setObject:forKey:"), dictionary_set_object_for_key,
                    OOP_OWNERSHIP_AUTO);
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
