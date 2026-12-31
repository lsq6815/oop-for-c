#include "oop_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Class Object, ObjectMeta, Value, Number, Pointer, Null, String, Array,
    Dictionary, AutoreleasePool, SelectorClass, MethodClass, PropertyClass;

static int g_state;

static Class *g_classes;
static size_t g_class_count;
static size_t g_class_capacity;

static SEL *g_selectors;
static size_t g_selector_count;
static size_t g_selector_capacity;

_Noreturn void oop_fatal(const char *fmt, ...) {
    va_list ap;
    fprintf(stderr, "oop: ");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fprintf(stderr, "\n");
    fflush(stderr);
    abort();
}

char *oop_strdup(const char *s) {
    size_t len = strlen(s) + 1;
    char *copy = malloc(len);
    if (!copy) oop_fatal("out of memory");
    memcpy(copy, s, len);
    return copy;
}

static void *xrealloc(void *ptr, size_t size) {
    void *p = realloc(ptr, size);
    if (!p) oop_fatal("out of memory");
    return p;
}

static Class find_class_by_name(const char *name) {
    for (size_t i = 0; i < g_class_count; i++) {
        if (strcmp(((struct oop_class *)g_classes[i])->name, name) == 0) {
            return g_classes[i];
        }
    }
    return nil;
}

static void register_class(Class cls) {
    if (g_class_count == g_class_capacity) {
        size_t newcap = g_class_capacity ? g_class_capacity * 2 : 32;
        g_classes = xrealloc(g_classes, newcap * sizeof(Class));
        g_class_capacity = newcap;
    }
    g_classes[g_class_count++] = cls;
}

static Class new_class_raw(const char *name, Class isa, Class superclass,
                           uint32_t flags, size_t instance_size) {
    struct oop_class *c = calloc(1, sizeof(*c));
    if (!c) oop_fatal("out of memory");
    c->base.isa = isa;
    c->base.refcount = 0;
    c->base.flags = OOP_OBJ_IMMORTAL;
    c->base.weak_targets = NULL;
    c->name = oop_strdup(name);
    c->superclass = superclass;
    c->isa_metaclass = isa;
    c->methods = nil;
    c->properties = nil;
    c->instance_size = instance_size;
    c->class_flags = flags;
    c->required_selectors = NULL;
    register_class((Class)c);
    return (Class)c;
}

static Class create_class_pair(const char *name, Class superclass) {
    size_t len = strlen(name);
    char *meta_name = malloc(len + sizeof("Meta"));
    if (!meta_name) oop_fatal("out of memory");
    memcpy(meta_name, name, len);
    memcpy(meta_name + len, "Meta", sizeof("Meta"));

    if (find_class_by_name(name) != nil) {
        oop_fatal("class name \"%s\" already exists", name);
    }
    if (find_class_by_name(meta_name) != nil) {
        oop_fatal("class name \"%s\" already exists", meta_name);
    }

    Class meta = new_class_raw(meta_name, ObjectMeta, object_getClass(superclass),
                               OOP_CLASS_METACLASS, sizeof(struct oop_class));
    free(meta_name);
    Class cls = new_class_raw(name, meta, superclass, 0, 0);
    ((struct oop_class *)cls)->isa_metaclass = meta;
    ((struct oop_class *)meta)->isa_metaclass = ObjectMeta;
    return cls;
}

int oop_is_class_object(id obj) {
    if (obj == nil) return 0;
    Class isa = object_getClass(obj);
    if (isa == nil) return 0;
    return (((struct oop_class *)isa)->class_flags & OOP_CLASS_METACLASS) != 0;
}

static void require_class(Class cls, const char *where) {
    if (!oop_is_class_object(cls)) {
        oop_fatal("%s: receiver is not a class object", where);
    }
}

void oop_ensure_init(void) {
    if (g_state == 0) oop_runtime_init();
}

void oop_runtime_init(void) {
    if (g_state != 0) return;
    g_state = 1;

    ObjectMeta = new_class_raw("ObjectMeta", nil, nil,
                               OOP_CLASS_METACLASS | OOP_CLASS_FINALIZED,
                               sizeof(struct oop_class));
    ((struct oop_class *)ObjectMeta)->base.isa = ObjectMeta;
    ((struct oop_class *)ObjectMeta)->isa_metaclass = ObjectMeta;

    Object = new_class_raw("Object", ObjectMeta, nil, OOP_CLASS_FINALIZED,
                           sizeof(struct oop_object));
    ((struct oop_class *)ObjectMeta)->superclass = Object;

    Value = create_class_pair("Value", Object);
    Number = create_class_pair("Number", Value);
    Pointer = create_class_pair("Pointer", Value);
    Null = create_class_pair("Null", Object);
    String = create_class_pair("String", Object);
    Array = create_class_pair("Array", Object);
    Dictionary = create_class_pair("Dictionary", Object);
    AutoreleasePool = create_class_pair("AutoreleasePool", Object);
    SelectorClass = create_class_pair("Selector", Object);
    MethodClass = create_class_pair("Method", Object);
    PropertyClass = create_class_pair("Property", Object);

    ((struct oop_class *)Value)->instance_size = sizeof(struct oop_object);
    ((struct oop_class *)Value)->class_flags |= OOP_CLASS_ABSTRACT | OOP_CLASS_FINALIZED;
    ((struct oop_class *)Null)->class_flags |= OOP_CLASS_INTERNAL;
    ((struct oop_class *)SelectorClass)->instance_size = sizeof(struct oop_selector);
    ((struct oop_class *)SelectorClass)->class_flags |= OOP_CLASS_INTERNAL | OOP_CLASS_FINALIZED;
    ((struct oop_class *)MethodClass)->instance_size = sizeof(struct oop_method);
    ((struct oop_class *)MethodClass)->class_flags |= OOP_CLASS_INTERNAL | OOP_CLASS_FINALIZED;
    ((struct oop_class *)PropertyClass)->instance_size = sizeof(struct oop_property);
    ((struct oop_class *)PropertyClass)->class_flags |= OOP_CLASS_INTERNAL | OOP_CLASS_FINALIZED;

    SEL *value_required = calloc(5, sizeof(SEL));
    if (!value_required) oop_fatal("out of memory");
    value_required[0] = sel("isEqual:");
    value_required[1] = sel("hash");
    value_required[2] = sel("copy");
    value_required[3] = sel("description");
    value_required[4] = nil;
    ((struct oop_class *)Value)->required_selectors = value_required;

    oop_object_install();
    oop_autorelease_pool_install();
    oop_number_install();
    oop_pointer_install();
    oop_null_install();
    oop_string_install();
    oop_array_install();
    oop_dictionary_install();

    g_state = 2;
}

/* Queries */

Class object_getClass(id obj) {
    if (obj == nil) return nil;
    return ((struct oop_object *)obj)->isa;
}

const char *class_getName(Class cls) {
    require_class(cls, "class_getName");
    return ((struct oop_class *)cls)->name;
}

Class class_getSuperclass(Class cls) {
    require_class(cls, "class_getSuperclass");
    return ((struct oop_class *)cls)->superclass;
}

Class class_getMetaclass(Class cls) {
    require_class(cls, "class_getMetaclass");
    return object_getClass(cls);
}

size_t class_getInstanceSize(Class cls) {
    require_class(cls, "class_getInstanceSize");
    if (!(((struct oop_class *)cls)->class_flags & OOP_CLASS_FINALIZED)) {
        class_finalize(cls);
    }
    return ((struct oop_class *)cls)->instance_size;
}

int class_isFinalized(Class cls) {
    require_class(cls, "class_isFinalized");
    return (((struct oop_class *)cls)->class_flags & OOP_CLASS_FINALIZED) != 0;
}

/* Class lifecycle */

Class class_create(const char *name, Class superclass) {
    oop_ensure_init();
    if (name == NULL || name[0] == '\0') {
        oop_fatal("class_create: empty class name");
    }
    if (superclass == nil || !oop_is_class_object(superclass)) {
        oop_fatal("class_create: invalid superclass for \"%s\"", name);
    }
    uint32_t super_flags = ((struct oop_class *)superclass)->class_flags;
    if (super_flags & OOP_CLASS_METACLASS) {
        oop_fatal("class_create: cannot subclass metaclass");
    }
    if (super_flags & OOP_CLASS_INTERNAL) {
        oop_fatal("class_create: cannot subclass internal class \"%s\"",
                  class_getName(superclass));
    }
    return create_class_pair(name, superclass);
}

static struct oop_method *find_own_method(Class cls, SEL name);

static void oop_check_required(Class cls) {
    struct oop_class *c = (struct oop_class *)cls;
    for (Class anc = c->superclass; anc != nil;
         anc = ((struct oop_class *)anc)->superclass) {
        struct oop_class *a = (struct oop_class *)anc;
        if (!(a->class_flags & OOP_CLASS_ABSTRACT)) continue;
        if (a->required_selectors == NULL) continue;
        for (SEL *req = a->required_selectors; *req != nil; req++) {
            int found = 0;
            for (Class from = cls; from != nil && from != anc;
                 from = ((struct oop_class *)from)->superclass) {
                if (find_own_method(from, *req) != NULL) {
                    found = 1;
                    break;
                }
            }
            if (!found) {
                oop_fatal("class \"%s\" does not implement required selector \"%s\" of abstract class \"%s\"",
                          c->name, sel_getName(*req), a->name);
            }
        }
    }
}

void class_finalize(Class cls) {
    oop_ensure_init();
    require_class(cls, "class_finalize");
    struct oop_class *c = (struct oop_class *)cls;
    if (c->class_flags & OOP_CLASS_METACLASS) {
        c->instance_size = sizeof(struct oop_class);
        c->class_flags |= OOP_CLASS_FINALIZED;
        return;
    }
    if (c->class_flags & OOP_CLASS_FINALIZED) return;
    if (c->superclass != nil &&
        !(((struct oop_class *)c->superclass)->class_flags & OOP_CLASS_FINALIZED)) {
        class_finalize(c->superclass);
    }
    size_t offset = c->superclass != nil
                        ? ((struct oop_class *)c->superclass)->instance_size
                        : 0;
    for (Property p = c->properties; p != nil; p = ((struct oop_property *)p)->next) {
        struct oop_property *prop = (struct oop_property *)p;
        prop->offset = offset;
        offset += sizeof(id);
    }
    c->instance_size = offset;
    if (c->instance_size < sizeof(struct oop_object)) {
        oop_fatal("class_finalize: class \"%s\" has invalid instance size %zu",
                  c->name, c->instance_size);
    }
    oop_check_required(cls);
    c->class_flags |= OOP_CLASS_FINALIZED;
}

void oop_finalize_builtin(Class cls) {
    require_class(cls, "oop_finalize_builtin");
    struct oop_class *c = (struct oop_class *)cls;
    if (c->instance_size < sizeof(struct oop_object)) {
        oop_fatal("oop_finalize_builtin: class \"%s\" has invalid instance size %zu",
                  c->name, c->instance_size);
    }
    oop_check_required(cls);
    c->class_flags |= OOP_CLASS_FINALIZED;
}

/* Selectors */

static struct oop_selector *as_selector(SEL s) {
    if (s == nil || object_getClass(s) != SelectorClass) {
        oop_fatal("invalid selector");
    }
    return (struct oop_selector *)s;
}

SEL sel_registerName(const char *name) {
    oop_ensure_init();
    if (name == NULL || name[0] == '\0') {
        oop_fatal("sel_registerName: empty selector name");
    }
    for (size_t i = 0; i < g_selector_count; i++) {
        struct oop_selector *s = (struct oop_selector *)g_selectors[i];
        if (strcmp(s->name, name) == 0) return g_selectors[i];
    }
    struct oop_selector *s = calloc(1, sizeof(*s));
    if (!s) oop_fatal("out of memory");
    s->base.isa = SelectorClass;
    s->base.refcount = 0;
    s->base.flags = OOP_OBJ_IMMORTAL;
    s->base.weak_targets = NULL;
    s->name = oop_strdup(name);
    s->arity = 0;
    for (const char *p = name; *p != '\0'; p++) {
        if (*p == ':') s->arity++;
    }
    if (g_selector_count == g_selector_capacity) {
        size_t newcap = g_selector_capacity ? g_selector_capacity * 2 : 64;
        g_selectors = xrealloc(g_selectors, newcap * sizeof(SEL));
        g_selector_capacity = newcap;
    }
    g_selectors[g_selector_count++] = (SEL)s;
    return (SEL)s;
}

const char *sel_getName(SEL s) {
    return as_selector(s)->name;
}

size_t sel_getArity(SEL s) {
    return as_selector(s)->arity;
}

/* Methods */

static int word_is(const char *name, size_t len, const char *word) {
    size_t wlen = strlen(word);
    return len == wlen && memcmp(name, word, wlen) == 0;
}

static int oop_default_returns_owned(SEL name) {
    const char *s = sel_getName(name);
    size_t len = strcspn(s, ":");
    return word_is(s, len, "alloc") || word_is(s, len, "new") ||
           word_is(s, len, "copy") || word_is(s, len, "mutableCopy");
}

Method oop_new_method(Class owner, SEL name, IMP imp, int returns_owned, Property property) {
    struct oop_selector *s = as_selector(name);
    if (imp == NULL) oop_fatal("cannot create method with NULL implementation");
    if (returns_owned == OOP_OWNERSHIP_AUTO) {
        returns_owned = oop_default_returns_owned(name);
    } else if (returns_owned != OOP_RETURNS_NOT_OWNED &&
               returns_owned != OOP_RETURNS_OWNED) {
        oop_fatal("invalid returns_owned value for selector \"%s\"", s->name);
    }
    struct oop_method *m = calloc(1, sizeof(*m));
    if (!m) oop_fatal("out of memory");
    m->base.isa = MethodClass;
    m->base.refcount = 0;
    m->base.flags = OOP_OBJ_IMMORTAL;
    m->base.weak_targets = NULL;
    m->name = name;
    m->imp = imp;
    m->owner = owner;
    m->returns_owned = returns_owned;
    m->property = property;
    m->next = nil;
    return (Method)m;
}

static struct oop_method *as_method(Method m) {
    if (m == nil || object_getClass(m) != MethodClass) {
        oop_fatal("invalid Method object");
    }
    return (struct oop_method *)m;
}

static struct oop_method *find_own_method(Class cls, SEL name) {
    struct oop_class *c = (struct oop_class *)cls;
    for (Method m = c->methods; m != nil; m = ((struct oop_method *)m)->next) {
        if (((struct oop_method *)m)->name == name) return (struct oop_method *)m;
    }
    return NULL;
}

Method oop_lookup_method(Class start, SEL name) {
    for (Class c = start; c != nil; c = ((struct oop_class *)c)->superclass) {
        struct oop_method *m = find_own_method(c, name);
        if (m != NULL) return (Method)m;
    }
    return nil;
}

void class_addMethod(Class cls, SEL name, IMP imp, int returns_owned) {
    oop_ensure_init();
    require_class(cls, "class_addMethod");
    struct oop_selector *s = as_selector(name);
    if (imp == NULL) {
        oop_fatal("class_addMethod: NULL implementation for \"%s\"", s->name);
    }
    struct oop_class *c = (struct oop_class *)cls;
    if (find_own_method(cls, name) != NULL) {
        oop_fatal("class_addMethod: duplicate method \"%s\" in class \"%s\"",
                  s->name, c->name);
    }
    struct oop_method *m = (struct oop_method *)oop_new_method(cls, name, imp,
                                                               returns_owned, nil);
    m->next = c->methods;
    c->methods = (Method)m;
}

void class_addClassMethod(Class cls, SEL name, IMP imp, int returns_owned) {
    oop_ensure_init();
    require_class(cls, "class_addClassMethod");
    if (((struct oop_class *)cls)->class_flags & OOP_CLASS_METACLASS) {
        oop_fatal("class_addClassMethod: receiver \"%s\" is a metaclass",
                  class_getName(cls));
    }
    class_addMethod(object_getClass(cls), name, imp, returns_owned);
}

void class_replaceMethod(Class cls, SEL name, IMP imp, int returns_owned) {
    oop_ensure_init();
    require_class(cls, "class_replaceMethod");
    struct oop_selector *s = as_selector(name);
    if (imp == NULL) {
        oop_fatal("class_replaceMethod: NULL implementation for \"%s\"", s->name);
    }
    struct oop_class *c = (struct oop_class *)cls;
    struct oop_method *prev = NULL;
    for (Method m = c->methods; m != nil; m = ((struct oop_method *)m)->next) {
        struct oop_method *cur = (struct oop_method *)m;
        if (cur->name == name) {
            struct oop_method *nm = (struct oop_method *)oop_new_method(
                cls, name, imp, returns_owned, nil);
            nm->next = cur->next;
            if (prev != NULL) prev->next = (Method)nm;
            else c->methods = (Method)nm;
            return;
        }
        prev = cur;
    }
    struct oop_method *nm = (struct oop_method *)oop_new_method(cls, name, imp,
                                                                returns_owned, nil);
    nm->next = c->methods;
    c->methods = (Method)nm;
}

Method class_getMethod(Class cls, SEL name) {
    oop_ensure_init();
    require_class(cls, "class_getMethod");
    as_selector(name);
    return oop_lookup_method(cls, name);
}

IMP class_getMethodImplementation(Class cls, SEL name) {
    Method m = class_getMethod(cls, name);
    return m != nil ? ((struct oop_method *)m)->imp : NULL;
}

SEL method_getName(Method m) {
    return as_method(m)->name;
}

IMP method_getImplementation(Method m) {
    return as_method(m)->imp;
}

Class method_getOwner(Method m) {
    return as_method(m)->owner;
}

int method_returnsOwned(Method m) {
    return as_method(m)->returns_owned;
}

/* Properties (fields) */

static int valid_property_name(const char *name) {
    if (name == NULL || name[0] < 'a' || name[0] > 'z') return 0;
    for (const char *p = name + 1; *p != '\0'; p++) {
        char ch = *p;
        int ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                 (ch >= '0' && ch <= '9') || ch == '_';
        if (!ok) return 0;
    }
    return 1;
}

static Property find_own_property(Class cls, const char *name) {
    for (Property p = ((struct oop_class *)cls)->properties; p != nil;
         p = ((struct oop_property *)p)->next) {
        if (strcmp(((struct oop_property *)p)->name, name) == 0) return p;
    }
    return nil;
}

Property class_addProperty(Class cls, const char *name, unsigned attrs) {
    oop_ensure_init();
    require_class(cls, "class_addProperty");
    struct oop_class *c = (struct oop_class *)cls;
    if (c->class_flags & OOP_CLASS_METACLASS) {
        oop_fatal("class_addProperty: receiver \"%s\" is a metaclass", c->name);
    }
    if (c->class_flags & OOP_CLASS_FINALIZED) {
        oop_fatal("class_addProperty: class \"%s\" is already finalized", c->name);
    }
    if (attrs != OOP_PROP_STRONG && attrs != OOP_PROP_WEAK &&
        attrs != OOP_PROP_COPY && attrs != OOP_PROP_ASSIGN) {
        oop_fatal("class_addProperty: invalid attributes %u for \"%s\"",
                  attrs, name != NULL ? name : "(null)");
    }
    if (!valid_property_name(name)) {
        oop_fatal("class_addProperty: invalid property name \"%s\" in class \"%s\"",
                  name != NULL ? name : "(null)", c->name);
    }
    for (Class k = cls; k != nil; k = ((struct oop_class *)k)->superclass) {
        if (find_own_property(k, name) != nil) {
            oop_fatal("class_addProperty: duplicate property \"%s\" in class \"%s\"",
                      name, c->name);
        }
    }

    SEL getter_sel = sel(name);
    size_t len = strlen(name);
    char *setter_name = malloc(len + sizeof("set:"));
    if (!setter_name) oop_fatal("out of memory");
    memcpy(setter_name, "set", 3);
    setter_name[3] = (char)(name[0] - 'a' + 'A');
    memcpy(setter_name + 4, name + 1, len - 1);
    setter_name[len + 3] = ':';
    setter_name[len + 4] = '\0';
    SEL setter_sel = sel_registerName(setter_name);
    free(setter_name);

    if (find_own_method(cls, getter_sel) != NULL ||
        find_own_method(cls, setter_sel) != NULL) {
        oop_fatal("class_addProperty: accessor for property \"%s\" already exists in class \"%s\"",
                  name, c->name);
    }

    struct oop_property *p = calloc(1, sizeof(*p));
    if (!p) oop_fatal("out of memory");
    p->base.isa = PropertyClass;
    p->base.refcount = 0;
    p->base.flags = OOP_OBJ_IMMORTAL;
    p->base.weak_targets = NULL;
    p->name = oop_strdup(name);
    p->attrs = attrs;
    p->offset = 0;
    p->owner = cls;
    p->getter = nil;
    p->setter = nil;
    p->next = nil;

    if (c->properties == nil) {
        c->properties = (Property)p;
    } else {
        Property tail = c->properties;
        while (((struct oop_property *)tail)->next != nil) {
            tail = ((struct oop_property *)tail)->next;
        }
        ((struct oop_property *)tail)->next = (Property)p;
    }

    struct oop_method *getter = (struct oop_method *)oop_new_method(
        cls, getter_sel, oop_property_get_imp, OOP_RETURNS_NOT_OWNED, (Property)p);
    getter->next = c->methods;
    c->methods = (Method)getter;
    struct oop_method *setter = (struct oop_method *)oop_new_method(
        cls, setter_sel, oop_property_set_imp, OOP_RETURNS_NOT_OWNED, (Property)p);
    setter->next = c->methods;
    c->methods = (Method)setter;
    p->getter = (Method)getter;
    p->setter = (Method)setter;
    return (Property)p;
}

Property class_getProperty(Class cls, const char *name) {
    oop_ensure_init();
    require_class(cls, "class_getProperty");
    if (name == NULL) oop_fatal("class_getProperty: NULL property name");
    for (Class k = cls; k != nil; k = ((struct oop_class *)k)->superclass) {
        Property p = find_own_property(k, name);
        if (p != nil) return p;
    }
    return nil;
}

static struct oop_property *as_property(Property prop) {
    if (prop == nil || object_getClass(prop) != PropertyClass) {
        oop_fatal("invalid Property object");
    }
    return (struct oop_property *)prop;
}

const char *property_getName(Property p) {
    return as_property(p)->name;
}

unsigned property_getAttributes(Property p) {
    return as_property(p)->attrs;
}

size_t property_getOffset(Property p) {
    struct oop_property *prop = as_property(p);
    if (!(((struct oop_class *)prop->owner)->class_flags & OOP_CLASS_FINALIZED)) {
        oop_fatal("property_getOffset: owning class \"%s\" is not finalized",
                  ((struct oop_class *)prop->owner)->name);
    }
    return prop->offset;
}

Method property_getGetter(Property p) {
    return as_property(p)->getter;
}

Method property_getSetter(Property p) {
    return as_property(p)->setter;
}

/* Hashing */

uint64_t oop_hash_u64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

int oop_is_kind_of(id obj, Class cls) {
    if (obj == nil || cls == nil) return 0;
    for (Class c = object_getClass(obj); c != nil; c = ((struct oop_class *)c)->superclass) {
        if (c == cls) return 1;
    }
    return 0;
}
