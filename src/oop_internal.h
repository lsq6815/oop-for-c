#ifndef OOP_INTERNAL_H
#define OOP_INTERNAL_H

#include "oop/oop.h"
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Object header flags. */
#define OOP_OBJ_IMMORTAL (1u << 0)

/* Class flags. */
#define OOP_CLASS_FINALIZED (1u << 0)
#define OOP_CLASS_ABSTRACT  (1u << 1)
#define OOP_CLASS_INTERNAL  (1u << 2)
#define OOP_CLASS_METACLASS (1u << 3)

struct oop_weak_link {
    id target;
    struct oop_weak_link *prev;
    struct oop_weak_link *next;
};

struct oop_object {
    Class isa;
    size_t refcount;
    uint32_t flags;
    struct oop_weak_link *weak_targets;
};

struct oop_class {
    struct oop_object base;
    const char *name;
    Class superclass;
    Class isa_metaclass;
    Method methods;
    Property properties;
    size_t instance_size;
    uint32_t class_flags;
    SEL *required_selectors;
};

struct oop_selector {
    struct oop_object base;
    char *name;
    size_t arity;
};

struct oop_method {
    struct oop_object base;
    SEL name;
    IMP imp;
    Class owner;
    int returns_owned;
    Property property;
    Method next;
};

struct oop_property {
    struct oop_object base;
    char *name;
    unsigned attrs;
    size_t offset;
    Class owner;
    Method getter;
    Method setter;
    Property next;
};

/* Number representation. */
enum {
    OOP_NUMBER_SIGNED = 0,
    OOP_NUMBER_UNSIGNED = 1,
    OOP_NUMBER_DOUBLE = 2
};

struct oop_number {
    struct oop_object base;
    int kind;
    union {
        long long s;
        unsigned long long u;
        double d;
    } value;
};

/* Pointer representation. */
struct oop_pointer {
    struct oop_object base;
    void *value;
};

/* Autorelease pool internal data. */
struct oop_autorelease_pool {
    struct oop_object base;
    id *objects;
    size_t count;
    size_t capacity;
    id previous;
    int active;
};

/* Fatal error reporting: prints "oop: <message>\n" to stderr and aborts. */
_Noreturn void oop_fatal(const char *fmt, ...);

/* Initialization. */
void oop_ensure_init(void);
char *oop_strdup(const char *s);

/* Introspection helpers. */
int oop_is_class_object(id obj);
int oop_is_kind_of(id obj, Class cls);
void oop_finalize_builtin(Class cls);
uint64_t oop_hash_u64(uint64_t x);

/* Method runtime. */
void oop_object_install(void);
void oop_autorelease_pool_install(void);
void oop_number_install(void);
void oop_pointer_install(void);
void oop_null_install(void);
void oop_string_install(void);
void oop_array_install(void);
void oop_dictionary_install(void);

Method oop_lookup_method(Class start, SEL name);
Method oop_new_method(Class owner, SEL name, IMP imp, int returns_owned, Property property);

/* Reference counting. */
id oop_alloc_raw(Class cls);
void oop_retain_raw(id obj);
void oop_release_raw(id obj);

/* Autorelease. */
void oop_autorelease_add(id obj);
id oop_autorelease_return(id obj);

/* Property accessors (installed by class_addProperty). */
id oop_property_get_imp(id self, Method _cmd, const id *args, size_t argc);
id oop_property_set_imp(id self, Method _cmd, const id *args, size_t argc);

/* Weak slots. */
id oop_weak_load(id *slot);
void oop_weak_store(id *slot, id new_target);

/* Number helpers. */
size_t oop_number_to_index(id n);

#endif
