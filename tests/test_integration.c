/*
 * Integration tests (Task 12).
 *
 * These tests use ONLY the public header <oop/oop.h>: every class, property,
 * method and object is assembled through the public runtime API, exactly as a
 * user of the library would do it.
 */
#include "oop/oop.h"
#include "test_harness.h"
#include <limits.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Small helpers (public API only)                                           */
/* ------------------------------------------------------------------------- */

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}

/* Converts a fresh +1 object into a +0 autoreleased object. */
static id ar_return(id obj) {
    return send(obj, sel("autorelease"));
}

static id autoreleased_int(int value) {
    return ar_return(box_int(value));
}

/* Appends a C string literal to a mutable String through a temporary +1 String. */
static void append_cstr(id string, const char *text) {
    id tmp = string_from_cstr(text);
    send(string, sel("appendString:"), tmp);
    send(tmp, sel("release"));
}

/* ------------------------------------------------------------------------- */
/* Runtime-assembled Animal / Person hierarchy                               */
/* ------------------------------------------------------------------------- */

static Class g_t12_animal;
static Class g_t12_person;

static int g_t12_person_deallocs;
static int g_t12_animal_deallocs;
static char g_t12_dealloc_order[4];
static size_t g_t12_dealloc_order_len;

static void t12_reset_dealloc_tracking(void) {
    g_t12_person_deallocs = 0;
    g_t12_animal_deallocs = 0;
    g_t12_dealloc_order_len = 0;
}

static void t12_log_dealloc(char who) {
    if (g_t12_dealloc_order_len < sizeof g_t12_dealloc_order) {
        g_t12_dealloc_order[g_t12_dealloc_order_len++] = who;
    }
}

/* Animal: -speak returns a new autoreleased String "...". */
static id t12_animal_speak(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return ar_return(string_from_cstr("..."));
}

/* Animal: +species returns a new autoreleased String "Animal". */
static id t12_animal_species(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return ar_return(string_from_cstr("Animal"));
}

/* Animal: -dealloc counts and chains to Object through super. */
static id t12_animal_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    g_t12_animal_deallocs++;
    t12_log_dealloc('A');
    return sendSuper(self, cmd, sel("dealloc"));
}

/* Person: -speak calls super, copies its result and appends " I am a person.". */
static id t12_person_speak(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    id base = sendSuper(self, cmd, sel("speak"));  /* +0 "...", owned by the pool */
    id out = send(base, sel("copy"));              /* +1 independent copy */
    id tail = string_from_cstr(" I am a person."); /* +1 */
    send(out, sel("appendString:"), tail);
    send(tail, sel("release"));
    return ar_return(out); /* +0 */
}

/* Person: -greet returns a new autoreleased "Hello, <name>!". */
static id t12_person_greet(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    id name = send(self, sel("name"));    /* +0 borrowed from the property slot */
    id out = string_from_cstr("Hello, "); /* +1 */
    id bang = string_from_cstr("!");      /* +1 */
    send(out, sel("appendString:"), name);
    send(out, sel("appendString:"), bang);
    send(bang, sel("release"));
    return ar_return(out); /* +0 */
}

/* Person: +species calls super (class-method dispatch through the metaclass chain). */
static id t12_person_species(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    id base = sendSuper(self, cmd, sel("species")); /* +0 "Animal" */
    id out = send(base, sel("copy"));               /* +1 */
    append_cstr(out, " (Person)");
    return ar_return(out); /* +0 */
}

/* Person: -dealloc counts, then chains to Animal's dealloc (and then Object's). */
static id t12_person_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    g_t12_person_deallocs++;
    t12_log_dealloc('P');
    return sendSuper(self, cmd, sel("dealloc"));
}

static void test_t12_person_with_super_weak_and_dealloc_chain(void) {
    oop_runtime_init();
    id pool = make_pool();
    t12_reset_dealloc_tracking();

    /* ---- Assemble the base class Animal ---- */
    g_t12_animal = class_create("T12Animal", Object);
    Property name_prop = class_addProperty(g_t12_animal, "name", OOP_PROP_STRONG);
    TEST_ASSERT_PTR_EQ(class_getProperty(g_t12_animal, "name"), name_prop);
    TEST_ASSERT(strcmp(property_getName(name_prop), "name") == 0);
    TEST_ASSERT_INT_EQ(property_getAttributes(name_prop), OOP_PROP_STRONG);
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getGetter(name_prop)), 0);
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getSetter(name_prop)), 0);
    TEST_ASSERT_PTR_EQ(method_getOwner(property_getGetter(name_prop)), g_t12_animal);
    TEST_ASSERT_PTR_EQ(method_getOwner(property_getSetter(name_prop)), g_t12_animal);
    class_addMethod(g_t12_animal, sel("speak"), t12_animal_speak, OOP_OWNERSHIP_AUTO);
    class_addMethod(g_t12_animal, sel("dealloc"), t12_animal_dealloc, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_t12_animal, sel("species"), t12_animal_species, OOP_OWNERSHIP_AUTO);

    TEST_ASSERT_INT_EQ(class_isFinalized(g_t12_animal), 0);
    class_finalize(g_t12_animal);
    TEST_ASSERT(class_isFinalized(g_t12_animal));
    size_t animal_size = class_getInstanceSize(g_t12_animal);
    class_finalize(g_t12_animal); /* idempotent */
    TEST_ASSERT_INT_EQ(class_getInstanceSize(g_t12_animal), animal_size);

    /* ---- Assemble the subclass Person ---- */
    g_t12_person = class_create("T12Person", g_t12_animal);
    TEST_ASSERT_INT_EQ(class_isFinalized(g_t12_person), 0);
    Property friend_prop = class_addProperty(g_t12_person, "friend", OOP_PROP_WEAK);
    Property age_prop = class_addProperty(g_t12_person, "age", OOP_PROP_COPY);
    TEST_ASSERT_INT_EQ(property_getAttributes(friend_prop), OOP_PROP_WEAK);
    TEST_ASSERT_INT_EQ(property_getAttributes(age_prop), OOP_PROP_COPY);
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getSetter(age_prop)),
                       0); /* copy setter is still +0 */
    TEST_ASSERT_PTR_EQ(class_getProperty(g_t12_person, "age"), age_prop);
    /* Inherited property lookup walks the superclass chain. */
    TEST_ASSERT_PTR_EQ(class_getProperty(g_t12_person, "name"), name_prop);
    TEST_ASSERT_PTR_EQ(class_getProperty(g_t12_animal, "age"), nil);
    TEST_ASSERT_PTR_EQ(class_getProperty(g_t12_animal, "friend"), nil);

    class_addMethod(g_t12_person, sel("speak"), t12_person_speak, OOP_OWNERSHIP_AUTO);
    class_addMethod(g_t12_person, sel("greet"), t12_person_greet, OOP_OWNERSHIP_AUTO);
    class_addMethod(g_t12_person, sel("dealloc"), t12_person_dealloc, OOP_OWNERSHIP_AUTO);
    class_finalize(g_t12_person);
    TEST_ASSERT(class_isFinalized(g_t12_person));
    class_finalize(g_t12_person); /* idempotent */
    /* Each declared Property gets one pointer-sized slot appended after the superclass. */
    size_t person_size = class_getInstanceSize(g_t12_person);
    TEST_ASSERT_INT_EQ(person_size, animal_size + 2 * sizeof(id));
    /* Slot offsets are only valid after finalize; declaration order is preserved. */
    TEST_ASSERT(property_getOffset(name_prop) < property_getOffset(friend_prop));
    TEST_ASSERT(property_getOffset(friend_prop) < property_getOffset(age_prop));
    TEST_ASSERT(property_getOffset(friend_prop) == property_getOffset(name_prop) + sizeof(id));
    TEST_ASSERT(property_getOffset(age_prop) == property_getOffset(friend_prop) + sizeof(id));

    /* ---- Class / metaclass / superclass graph ---- */
    TEST_ASSERT(strcmp(class_getName(g_t12_animal), "T12Animal") == 0);
    TEST_ASSERT(strcmp(class_getName(g_t12_person), "T12Person") == 0);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(g_t12_animal), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(g_t12_person), g_t12_animal);
    Class animal_meta = class_getMetaclass(g_t12_animal);
    Class person_meta = class_getMetaclass(g_t12_person);
    TEST_ASSERT_PTR_EQ(object_getClass(g_t12_person), person_meta);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(person_meta), animal_meta);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(animal_meta), ObjectMeta);
    TEST_ASSERT(strcmp(class_getName(person_meta), "T12PersonMeta") == 0);
    TEST_ASSERT(strcmp(class_getName(animal_meta), "T12AnimalMeta") == 0);
    /* Class method lookup: Person's metaclass finds Animal's +species through the meta chain. */
    Method inherited_species = class_getMethod(person_meta, sel("species"));
    TEST_ASSERT(inherited_species != nil);
    TEST_ASSERT_PTR_EQ(method_getOwner(inherited_species), animal_meta);

    /* ---- alloc/new and basic identity ---- */
    id p = send(send(g_t12_person, sel("alloc")), sel("init"));
    id p2 = send(g_t12_person, sel("new"));
    TEST_ASSERT_PTR_EQ(send(p, sel("class")), g_t12_person);
    TEST_ASSERT_PTR_EQ(send(p, sel("superclass")), g_t12_animal);
    TEST_ASSERT_PTR_EQ(send(p2, sel("class")), g_t12_person);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(p, sel("retainCount"))), 1);
    send(p2, sel("release")); /* +1 from new -> dealloc */
    TEST_ASSERT_INT_EQ(g_t12_person_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_t12_animal_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_order_len, 2);
    TEST_ASSERT(g_t12_dealloc_order[0] == 'P' && g_t12_dealloc_order[1] == 'A');

    /* ---- Strong property: setName: retains; caller keeps its own +1 ---- */
    id name = string_from_cstr("Alice"); /* +1 caller-owned */
    send(p, sel("setName:"), name);
    TEST_ASSERT_PTR_EQ(send(p, sel("name")), name);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(name, sel("retainCount"))), 2); /* caller + strong slot */
    send(name, sel("release"));
    TEST_ASSERT_PTR_EQ(send(p, sel("name")), name); /* the slot still owns one reference */
    TEST_ASSERT_INT_EQ(unbox_ullong(send(name, sel("retainCount"))), 1);

    /* ---- Copy property: setAge: stores the copy returned by -copy ---- */
    id age = box_int(30); /* +1 caller-owned */
    send(p, sel("setAge:"), age);
    TEST_ASSERT_PTR_EQ(send(p, sel("age")), age); /* Number's -copy returns self, retained */
    TEST_ASSERT_INT_EQ(unbox_ullong(send(age, sel("retainCount"))), 2); /* caller + copied slot */
    send(age, sel("release"));
    TEST_ASSERT_INT_EQ(unbox_int(send(p, sel("age"))), 30);

    /* ---- Weak property: does not retain and auto-nils when the target dies ---- */
    t12_reset_dealloc_tracking();
    id friend = send(g_t12_person, sel("new"));
    send(p, sel("setFriend:"), friend);
    TEST_ASSERT_PTR_EQ(send(p, sel("friend")), friend);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(friend, sel("retainCount"))),
                       1);        /* weak slot does not retain */
    send(friend, sel("release")); /* friend is a Person: its dealloc runs P then A */
    TEST_ASSERT_PTR_EQ(send(p, sel("friend")), nil);
    TEST_ASSERT_INT_EQ(g_t12_person_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_t12_animal_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_order_len, 2);
    TEST_ASSERT(g_t12_dealloc_order[0] == 'P' && g_t12_dealloc_order[1] == 'A');

    /* ---- Base class instance: inherited speak, isKindOf:/isMemberOf: ---- */
    t12_reset_dealloc_tracking(); /* reset before checking further deallocs */
    id a = send(g_t12_animal, sel("new"));
    TEST_ASSERT_PTR_EQ(send(a, sel("class")), g_t12_animal);
    TEST_ASSERT(strcmp(string_cstr(send(a, sel("speak"))), "...") == 0);
    TEST_ASSERT(unbox_bool(send(a, sel("isMemberOf:"), g_t12_animal)));
    TEST_ASSERT(!unbox_bool(send(a, sel("isMemberOf:"), g_t12_person)));
    TEST_ASSERT(unbox_bool(send(a, sel("isKindOf:"), Object)));
    TEST_ASSERT(!unbox_bool(send(a, sel("isKindOf:"), g_t12_person)));
    send(a, sel("release"));
    TEST_ASSERT_INT_EQ(g_t12_animal_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_t12_person_deallocs, 0);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_order_len, 1);
    TEST_ASSERT(g_t12_dealloc_order[0] == 'A');

    /* ---- Instance methods on Person: greet, overridden speak via super ---- */
    t12_reset_dealloc_tracking(); /* reset before checking p's own dealloc */
    id greeting = send(p, sel("greet"));
    TEST_ASSERT(greeting != nil);
    TEST_ASSERT(strcmp(string_cstr(greeting), "Hello, Alice!") == 0);
    id speech = send(p, sel("speak"));
    TEST_ASSERT(strcmp(string_cstr(speech), "... I am a person.") == 0);
    TEST_ASSERT(unbox_bool(send(p, sel("isKindOf:"), g_t12_person)));
    TEST_ASSERT(unbox_bool(send(p, sel("isKindOf:"), g_t12_animal)));
    TEST_ASSERT(unbox_bool(send(p, sel("isKindOf:"), Object)));
    TEST_ASSERT(!unbox_bool(send(p, sel("isKindOf:"), String)));
    TEST_ASSERT(unbox_bool(send(p, sel("isMemberOf:"), g_t12_person)));
    TEST_ASSERT(!unbox_bool(send(p, sel("isMemberOf:"), g_t12_animal)));
    TEST_ASSERT(unbox_bool(send(p, sel("respondsToSelector:"), sel("greet"))));
    TEST_ASSERT(unbox_bool(send(p, sel("respondsToSelector:"), sel("speak"))));
    TEST_ASSERT(unbox_bool(send(p, sel("respondsToSelector:"), sel("setName:"))));
    TEST_ASSERT(!unbox_bool(send(p, sel("respondsToSelector:"), sel("bark"))));
    TEST_ASSERT(strncmp(string_cstr(send(p, sel("description"))), "<T12Person: 0x", 14) == 0);

    /* ---- Class methods: inherited +species, then an override added after finalize ---- */
    TEST_ASSERT(strcmp(string_cstr(send(g_t12_animal, sel("species"))), "Animal") == 0);
    TEST_ASSERT(strcmp(string_cstr(send(g_t12_person, sel("species"))), "Animal") ==
                0); /* inherited */
    class_addClassMethod(g_t12_person, sel("species"), t12_person_species, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT(strcmp(string_cstr(send(g_t12_person, sel("species"))), "Animal (Person)") == 0);
    TEST_ASSERT(strcmp(string_cstr(send(g_t12_animal, sel("species"))), "Animal") == 0);

    /* ---- Releasing p runs Person's -dealloc, then Animal's, then Object's cleanup ---- */
    send(p, sel("release"));
    TEST_ASSERT_INT_EQ(g_t12_person_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_t12_animal_deallocs, 1);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_order_len, 2);
    TEST_ASSERT(g_t12_dealloc_order[0] == 'P' && g_t12_dealloc_order[1] == 'A');

    send(pool, sel("drain"));
}

/* ------------------------------------------------------------------------- */
/* Foundation classes: String, Number, Null, Array, Dictionary               */
/* ------------------------------------------------------------------------- */

static void test_t12_foundation_values_and_containers(void) {
    oop_runtime_init();
    id pool = make_pool();

    /* ---- String: creation, length, self-append, copy isolation ---- */
    id str = string_from_cstr("Hello"); /* +1 */
    TEST_ASSERT(strcmp(string_cstr(str), "Hello") == 0);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(str, sel("length"))), 5);
    send(str, sel("appendString:"), str); /* self-append is supported */
    TEST_ASSERT(strcmp(string_cstr(str), "HelloHello") == 0);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(str, sel("length"))), 10);
    id str_copy = send(str, sel("copy")); /* +1, independent */
    TEST_ASSERT(str_copy != str);
    TEST_ASSERT(unbox_bool(send(str_copy, sel("isEqual:"), str)));
    append_cstr(str, "!");
    TEST_ASSERT(strcmp(string_cstr(str), "HelloHello!") == 0);
    TEST_ASSERT(strcmp(string_cstr(str_copy), "HelloHello") == 0);
    TEST_ASSERT(!unbox_bool(send(str_copy, sel("isEqual:"), str)));
    send(str_copy, sel("release"));
    send(str, sel("release"));

    /* ---- Null: immortal singleton, <Null> description, boxed nil ---- */
    id nul = null_object(); /* +0 immortal */
    TEST_ASSERT_PTR_EQ(send(Null, sel("null")), nul);
    TEST_ASSERT(strcmp(string_cstr(send(nul, sel("description"))), "<Null>") == 0);
    TEST_ASSERT(unbox_bool(send(nul, sel("isEqual:"), nul)));
    TEST_ASSERT(!unbox_bool(send(nul, sel("isEqual:"), nil)));
    TEST_ASSERT(!unbox_bool(send(nul, sel("isEqual:"), Object)));
    TEST_ASSERT_PTR_EQ(send(nul, sel("copy")), nul); /* immortal: copy returns self, no retain */
    TEST_ASSERT(unbox_ullong(send(nul, sel("retainCount"))) == UINT64_MAX);

    /* ---- Number: boxing / unboxing round trips ---- */
    id n_int = box_int(42);             /* +1 */
    id n_double = box_double(42.0);     /* +1 */
    id n_float = box_float(1.25f);      /* +1 */
    id n_bool = box_bool(true);         /* +1 */
    id n_ll = box_llong(-9000000000LL); /* +1 */
    id n_ull = box_ullong(ULLONG_MAX);  /* +1 */
    TEST_ASSERT_INT_EQ(unbox_int(n_int), 42);
    TEST_ASSERT(unbox_double(n_double) == 42.0);
    TEST_ASSERT(unbox_double(n_int) == 42.0);
    TEST_ASSERT_INT_EQ(unbox_int(n_double), 42);
    TEST_ASSERT(unbox_float(n_float) == 1.25f);
    TEST_ASSERT(unbox_bool(n_bool));
    TEST_ASSERT_INT_EQ(unbox_llong(n_ll), -9000000000LL);
    TEST_ASSERT(unbox_ullong(n_ull) == ULLONG_MAX);
    TEST_ASSERT(strcmp(string_cstr(send(n_int, sel("description"))), "42") == 0);

    /* ---- Number: isEqual: is mathematical; hash agrees across kinds ---- */
    TEST_ASSERT(unbox_bool(send(n_int, sel("isEqual:"), n_double)));
    TEST_ASSERT(unbox_bool(send(n_double, sel("isEqual:"), n_int)));
    TEST_ASSERT(unbox_ullong(send(n_int, sel("hash"))) ==
                unbox_ullong(send(n_double, sel("hash"))));
    TEST_ASSERT(!unbox_bool(send(n_int, sel("isEqual:"), n_float)));
    TEST_ASSERT(!unbox_bool(send(n_int, sel("isEqual:"), nil)));
    id non_number = string_from_cstr("42"); /* +1 */
    TEST_ASSERT(!unbox_bool(send(n_int, sel("isEqual:"), non_number)));
    send(non_number, sel("release"));

    /* ---- Number: copy returns self, retained (+1) ---- */
    id n_copy = send(n_int, sel("copy")); /* +1 */
    TEST_ASSERT_PTR_EQ(n_copy, n_int);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(n_int, sel("retainCount"))), 2);
    send(n_copy, sel("release"));
    TEST_ASSERT_INT_EQ(unbox_ullong(send(n_int, sel("retainCount"))), 1);
    send(n_int, sel("release"));
    send(n_double, sel("release"));
    send(n_float, sel("release"));
    send(n_bool, sel("release"));
    send(n_ll, sel("release"));
    send(n_ull, sel("release"));

    /* ---- Array: String, Number and Null elements; description; copy ---- */
    id arr = send(Array, sel("new")); /* +1 */
    TEST_ASSERT_INT_EQ(unbox_ullong(send(arr, sel("count"))), 0);
    id arr_str = string_from_cstr("alpha"); /* +1 */
    id arr_num = box_int(7);                /* +1 */
    send(arr, sel("addObject:"), arr_str);  /* Array retains its own references */
    send(arr, sel("addObject:"), arr_num);
    send(arr, sel("addObject:"), nul);
    send(arr_str, sel("release"));
    send(arr_num, sel("release"));
    TEST_ASSERT_INT_EQ(unbox_ullong(send(arr, sel("count"))), 3);
    TEST_ASSERT_PTR_EQ(send(arr, sel("objectAtIndex:"), autoreleased_int(0)), arr_str);
    TEST_ASSERT_PTR_EQ(send(arr, sel("objectAtIndex:"), autoreleased_int(1)), arr_num);
    TEST_ASSERT_PTR_EQ(send(arr, sel("objectAtIndex:"), autoreleased_int(2)), nul);
    TEST_ASSERT_INT_EQ(unbox_int(send(arr, sel("objectAtIndex:"), autoreleased_int(1))), 7);
    TEST_ASSERT(strcmp(string_cstr(send(arr, sel("description"))), "[alpha, 7, <Null>]") == 0);
    id seven = box_int(7);
    TEST_ASSERT(unbox_bool(send(arr, sel("containsObject:"), seven)));
    send(seven, sel("release"));
    id beta = string_from_cstr("beta"); /* +1 */
    TEST_ASSERT(!unbox_bool(send(arr, sel("containsObject:"), beta)));
    send(beta, sel("release"));

    id arr_copy = send(arr, sel("copy")); /* +1 */
    TEST_ASSERT(arr_copy != arr);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(arr_copy, sel("count"))), 3);
    TEST_ASSERT(unbox_bool(send(arr_copy, sel("isEqual:"), arr)));
    TEST_ASSERT(unbox_ullong(send(arr_copy, sel("hash"))) == unbox_ullong(send(arr, sel("hash"))));
    send(arr_copy, sel("release"));
    send(arr, sel("release")); /* releases alpha, 7 and Null (Null is immortal) */

    /* ---- Dictionary: String keys are copied on insert; Null is a boxed nil value ---- */
    id dict = send(Dictionary, sel("new")); /* +1 */
    TEST_ASSERT_INT_EQ(unbox_ullong(send(dict, sel("count"))), 0);
    id key = string_from_cstr("name");              /* +1, caller-owned mutable key */
    id val = string_from_cstr("Alice");             /* +1 */
    send(dict, sel("setObject:forKey:"), val, key); /* dictionary stores its own copy of key */
    append_cstr(key, " (mutated)");           /* mutating the original must not affect lookup */
    id key_empty = string_from_cstr("empty"); /* +1 */
    send(dict, sel("setObject:forKey:"), nul, key_empty); /* Null as boxed nil value */
    TEST_ASSERT_INT_EQ(unbox_ullong(send(dict, sel("count"))), 2);

    id lookup_name = string_from_cstr("name"); /* +1 */
    id got_name = send(dict, sel("objectForKey:"), lookup_name);
    TEST_ASSERT_PTR_EQ(got_name, val);                              /* borrowed value */
    TEST_ASSERT_PTR_EQ(send(dict, sel("objectForKey:"), key), nil); /* mutated key is not found */
    id lookup_empty = string_from_cstr("empty");                    /* +1 */
    TEST_ASSERT_PTR_EQ(send(dict, sel("objectForKey:"), lookup_empty), nul);
    TEST_ASSERT_PTR_EQ(send(dict, sel("objectForKey:"), lookup_name), val); /* still reachable */

    /* Re-setting the same key/value pair keeps the entry intact. */
    send(dict, sel("setObject:forKey:"), val, lookup_name);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(dict, sel("count"))), 2);

    id dict_desc = send(dict, sel("description"));
    const char *dict_desc_cstr = string_cstr(dict_desc);
    TEST_ASSERT(strstr(dict_desc_cstr, "name = Alice") != NULL);
    TEST_ASSERT(strstr(dict_desc_cstr, "empty = <Null>") != NULL);

    id keys = send(dict, sel("allKeys")); /* +0 autoreleased Array */
    TEST_ASSERT(keys != nil);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(keys, sel("count"))), 2);
    TEST_ASSERT(unbox_bool(send(keys, sel("containsObject:"), lookup_name)));
    TEST_ASSERT(unbox_bool(send(keys, sel("containsObject:"), lookup_empty)));

    id dict_copy = send(dict, sel("copy")); /* +1 independent copy */
    TEST_ASSERT(dict_copy != dict);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(dict_copy, sel("count"))), 2);
    TEST_ASSERT(unbox_bool(send(dict_copy, sel("isEqual:"), dict)));
    TEST_ASSERT(unbox_ullong(send(dict_copy, sel("hash"))) ==
                unbox_ullong(send(dict, sel("hash"))));
    TEST_ASSERT_PTR_EQ(send(dict_copy, sel("objectForKey:"), lookup_name), val);
    send(dict_copy, sel("release"));

    /* Removing a key releases the dictionary's references and shrinks the count. */
    send(dict, sel("removeObjectForKey:"), lookup_empty);
    TEST_ASSERT_INT_EQ(unbox_ullong(send(dict, sel("count"))), 1);
    TEST_ASSERT_PTR_EQ(send(dict, sel("objectForKey:"), lookup_empty), nil);

    send(key, sel("release"));
    send(key_empty, sel("release"));
    send(lookup_name, sel("release"));
    send(lookup_empty, sel("release"));
    send(val, sel("release")); /* dict still holds its own retain until released below */
    id lookup_again = string_from_cstr("name");
    TEST_ASSERT_PTR_EQ(send(dict, sel("objectForKey:"), lookup_again), val);
    send(lookup_again, sel("release"));
    send(dict, sel("release"));

    send(pool, sel("drain"));
}

/* ------------------------------------------------------------------------- */
/* Dealloc ordering, strong field cleanup and nested autorelease pools       */
/* ------------------------------------------------------------------------- */

static Class g_t12_tracker;
static int g_t12_tracker_deallocs;
static int g_t12_tracker_spawn;
static int g_t12_dealloc_tags[8];
static size_t g_t12_dealloc_tag_count;

static void t12_record_dealloc(int tag) {
    if (g_t12_dealloc_tag_count < sizeof g_t12_dealloc_tags / sizeof g_t12_dealloc_tags[0]) {
        g_t12_dealloc_tags[g_t12_dealloc_tag_count++] = tag;
    }
}

/* Returns a new +1 T12Tracker whose "tag" property holds a boxed copy of tag. */
static id t12_tracker_new(int tag) {
    id obj = send(g_t12_tracker, sel("new"));
    id boxed = box_int(tag);
    send(obj, sel("setTag:"), boxed);
    send(boxed, sel("release"));
    return obj;
}

static id t12_tracker_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    g_t12_tracker_deallocs++;
    t12_record_dealloc(
        unbox_int(send(self, sel("tag")))); /* read the tag before super clears slots */
    if (g_t12_tracker_spawn > 0) {
        g_t12_tracker_spawn--;
        id spawned = t12_tracker_new(99);  /* +1 */
        send(spawned, sel("autorelease")); /* pool is already popped -> lands in the outer pool */
    }
    return sendSuper(self, cmd, sel("dealloc"));
}

static void test_t12_dealloc_chain_and_nested_pools(void) {
    oop_runtime_init();
    id outer = make_pool();

    g_t12_tracker = class_create("T12Tracker", Object);
    (void)class_addProperty(g_t12_tracker, "tag", OOP_PROP_STRONG);
    (void)class_addProperty(g_t12_tracker, "child", OOP_PROP_STRONG);
    class_addMethod(g_t12_tracker, sel("dealloc"), t12_tracker_dealloc, OOP_OWNERSHIP_AUTO);
    class_finalize(g_t12_tracker);

    /* Subclass -dealloc body runs first; Object's -dealloc releases strong fields afterwards. */
    g_t12_tracker_deallocs = 0;
    g_t12_tracker_spawn = 0;
    g_t12_dealloc_tag_count = 0;
    id parent = t12_tracker_new(1);
    id child = t12_tracker_new(2);
    send(parent, sel("setChild:"), child); /* strong: retains child */
    TEST_ASSERT_INT_EQ(unbox_ullong(send(child, sel("retainCount"))), 2); /* caller + strong slot */
    send(child, sel("release")); /* only the parent's strong slot keeps child alive */
    TEST_ASSERT_INT_EQ(g_t12_tracker_deallocs, 0);
    send(parent, sel("release"));
    TEST_ASSERT_INT_EQ(g_t12_tracker_deallocs, 2);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_tag_count, 2);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_tags[0], 1); /* parent's dealloc body first */
    TEST_ASSERT_INT_EQ(g_t12_dealloc_tags[1],
                       2); /* then the strong child, released by Object's dealloc */

    /* An inner pool releases its autoreleased objects in insertion order; the outer pool stays
     * alive. */
    g_t12_tracker_deallocs = 0;
    g_t12_dealloc_tag_count = 0;
    id inner = make_pool();
    id t1 = t12_tracker_new(10);
    id t2 = t12_tracker_new(11);
    send(t1, sel("autorelease"));
    send(t2, sel("autorelease"));
    TEST_ASSERT_INT_EQ(unbox_ullong(send(t1, sel("retainCount"))),
                       1); /* autorelease keeps the count */
    TEST_ASSERT_INT_EQ(g_t12_tracker_deallocs, 0);
    send(inner, sel("drain"));
    TEST_ASSERT_INT_EQ(g_t12_tracker_deallocs, 2);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_tag_count, 2);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_tags[0], 10);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_tags[1], 11);

    /* An object autoreleased from inside -dealloc goes to the outer pool: the inner pool is already
     * popped. */
    g_t12_tracker_deallocs = 0;
    g_t12_dealloc_tag_count = 0;
    g_t12_tracker_spawn = 1;
    inner = make_pool();
    id t3 = t12_tracker_new(20);
    send(t3, sel("autorelease"));
    send(inner, sel("drain"));
    TEST_ASSERT_INT_EQ(g_t12_tracker_deallocs,
                       1); /* only t3; the spawned tracker waits in the outer pool */
    TEST_ASSERT_INT_EQ(g_t12_dealloc_tag_count, 1);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_tags[0], 20);
    send(outer, sel("drain"));
    TEST_ASSERT_INT_EQ(g_t12_tracker_deallocs, 2);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_tag_count, 2);
    TEST_ASSERT_INT_EQ(g_t12_dealloc_tags[1], 99);
}

void oop_register_integration_tests(void) {
    oop_test_add("t12_person_with_super_weak_and_dealloc_chain",
                 test_t12_person_with_super_weak_and_dealloc_chain, 0);
    oop_test_add("t12_foundation_values_and_containers", test_t12_foundation_values_and_containers,
                 0);
    oop_test_add("t12_dealloc_chain_and_nested_pools", test_t12_dealloc_chain_and_nested_pools, 0);
}
