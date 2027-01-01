/*
 * person_sugar_demo.c - sugar-flavored mirror of person_core_demo.c (target: oop_demo_sugar).
 *
 * Pure-core counterpart: examples/person_core_demo.c (target: oop_demo_core).
 * Side-by-side diff: git diff --no-index examples/person_core_demo.c examples/person_sugar_demo.c
 *
 * This file includes <oop/oop.h> plus the optional sugar header <oop_sugar/oop_sugar.h>.
 * Every runtime behavior and MRC rule is identical to the pure-core version; macros only
 * shorten common message sends and built-in container operations. Operations that sugar
 * intentionally does not wrap (class assembly, sendSuper, property getters/setters, C boxing
 * and string bridges, custom selectors like speak/greet) are left as raw send / C calls so
 * the diff shows the real boundary of the sugar layer.
 *
 * Ownership convention used below (unchanged from core):
 *   +1 objects (box_*, string_from_*, alloc/new/OBJECT_ALLOC/OBJECT_NEW, copy) are owned by
 *      the caller and released with release(x) or handed to a pool via autorelease(x).
 *   +0 objects returned by ordinary methods are borrowed or autoreleased.
 *   Scalar sugar like retain_count/equal/hash returns C values unboxed from autoreleased
 *   Number temporaries, so non-nil receivers still run inside an active pool.
 */
#include <oop/oop.h>
#include <oop_sugar/oop_sugar.h>
#include <stdio.h>

/* Appends a C string to a mutable String through a temporary +1 String (uses STRING_APPEND_STRING).
 */
static void append_cstr(id string, const char *text) {
    id tmp = string_from_cstr(text);
    STRING_APPEND_STRING(string, tmp);
    release(tmp);
}

static void print_section(const char *title) {
    printf("\n--- %s ---\n", title);
}

static const char *yes_no(int value) {
    return value ? "yes" : "no";
}

static const char *attr_name(unsigned attrs) {
    switch (attrs) {
    case OOP_PROP_STRONG:
        return "strong";
    case OOP_PROP_WEAK:
        return "weak";
    case OOP_PROP_COPY:
        return "copy";
    case OOP_PROP_ASSIGN:
        return "assign";
    default:
        return "unknown";
    }
}

/* ------------------------------------------------------------------------- */
/* Methods of the runtime-assembled classes                                  */
/* ------------------------------------------------------------------------- */

/* Animal -speak: returns a new autoreleased String "...". */
static id animal_speak(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return autorelease(string_from_cstr("..."));
}

/* Animal +species: returns a new autoreleased String "Animal". */
static id animal_species(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return autorelease(string_from_cstr("Animal"));
}

/*
 * Person -speak: overrides Animal's -speak. sendSuper stays raw (sugar has no super macro);
 * copy/autorelease become sugar. Ownership and pool behavior are unchanged.
 */
static id person_speak(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    id base = sendSuper(self, cmd, sel("speak")); /* +0 "...", owned by the pool */
    id out = copy(base);                          /* +1 independent copy */
    append_cstr(out, " I am a person.");
    return autorelease(out); /* pool owns it; caller gets +0 */
}

/* Person -greet: returns a new autoreleased String "Hello, <name>!". */
static id person_greet(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    id name = send(self, sel("name")); /* property getter: raw send (no getter sugar) */
    id out = string_from_cstr("Hello, ");
    id bang = string_from_cstr("!");
    STRING_APPEND_STRING(out, name);
    STRING_APPEND_STRING(out, bang);
    release(bang);
    return autorelease(out);
}

/* Person +species: overrides the inherited class method and calls super. */
static id person_species(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)args;
    (void)argc;
    id base = sendSuper(self, cmd, sel("species")); /* +0 "Animal" via Animal's metaclass */
    id out = copy(base);
    append_cstr(out, " (Person)");
    return autorelease(out);
}

/* Person -dealloc: prints a line, then chains to the superclass implementation. */
static id person_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    id name = send(self, sel("name"));
    printf("[dealloc] Person \"%s\"\n", name != nil ? string_cstr(name) : "(no name)");
    return sendSuper(self, cmd, sel("dealloc"));
}

/* ------------------------------------------------------------------------- */
/* Runtime class assembly (identical in both demos: sugar does not wrap class DSL) */
/* ------------------------------------------------------------------------- */

static Class build_animal(void) {
    Class cls = class_create("Animal", Object);
    (void)class_addProperty(cls, "name", OOP_PROP_STRONG);
    class_addMethod(cls, sel("speak"), animal_speak, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(cls, sel("species"), animal_species, OOP_OWNERSHIP_AUTO);
    class_finalize(cls);
    return cls;
}

static Class build_person(Class animal) {
    Class cls = class_create("Person", animal);
    (void)class_addProperty(cls, "friend", OOP_PROP_WEAK);
    (void)class_addProperty(cls, "age", OOP_PROP_COPY);
    class_addMethod(cls, sel("speak"), person_speak, OOP_OWNERSHIP_AUTO);
    class_addMethod(cls, sel("greet"), person_greet, OOP_OWNERSHIP_AUTO);
    class_addMethod(cls, sel("dealloc"), person_dealloc, OOP_OWNERSHIP_AUTO);
    class_finalize(cls);
    return cls;
}

/* ------------------------------------------------------------------------- */
/* main                                                                      */
/* ------------------------------------------------------------------------- */

int main(void) {
    oop_runtime_init();

    /* POOL_NEW; declares a block-local pool variable (no name to invent) and pushes it. */
    POOL_NEW;

    /* --------------------------------------------------------------------- */
    print_section("1. Classes assembled at runtime");
    Class animal = build_animal();
    Class person = build_person(animal);

    printf("Animal: name=%s superclass=%s metaclass=%s\n", class_getName(animal),
           class_getName(class_getSuperclass(animal)), class_getName(class_getMetaclass(animal)));
    printf("Person: name=%s superclass=%s metaclass=%s\n", class_getName(person),
           class_getName(class_getSuperclass(person)), class_getName(class_getMetaclass(person)));
    printf("Person finalized=%s instance size=%lu bytes\n", yes_no(class_isFinalized(person)),
           (unsigned long)class_getInstanceSize(person));

    static const char *const property_names[] = {"name", "friend", "age"};
    for (size_t i = 0; i < sizeof property_names / sizeof property_names[0]; i++) {
        Property prop = class_getProperty(person, property_names[i]);
        printf("Person property %-6s attr=%-6s slot offset=%lu\n", property_getName(prop),
               attr_name(property_getAttributes(prop)), (unsigned long)property_getOffset(prop));
    }

    /* --------------------------------------------------------------------- */
    print_section("2. A Person: strong name and copied age");
    id alice = OBJECT_NEW(person); /* +1: sugar for send(person, sel("new")) */
    id alice_name = string_from_cstr("Alice");
    send(alice, sel("setName:"), alice_name); /* property setter: raw send */
    printf("name retainCount right after setName: %llu\n", retain_count(alice_name));
    release(alice_name);
    printf("Alice.name = %s (retainCount %llu after caller release)\n",
           string_cstr(send(alice, sel("name"))), retain_count(alice_name));

    id age = box_int(30);             /* box_* C entry points stay raw */
    send(alice, sel("setAge:"), age); /* setter: raw send; copy semantics unchanged */
    printf("age retainCount after copy setter: %llu (Number -copy returns self, retained)\n",
           retain_count(age));
    release(age);
    printf("Alice.age = %d\n", unbox_int(send(alice, sel("age"))));

    /* --------------------------------------------------------------------- */
    print_section("3. Instance methods, super dispatch and class methods");
    printf("greet -> %s\n", string_cstr(send(alice, sel("greet"))));
    printf("speak -> %s\n", string_cstr(send(alice, sel("speak"))));
    printf("Animal +species -> %s\n", string_cstr(send(animal, sel("species"))));
    printf("Person +species (inherited from Animal's metaclass) -> %s\n",
           string_cstr(send(person, sel("species"))));

    class_addClassMethod(person, sel("species"), person_species, OOP_OWNERSHIP_AUTO);
    printf("Person +species (overridden, calls super) -> %s\n",
           string_cstr(send(person, sel("species"))));

    printf("alice isKindOf:Animal=%s isKindOf:Object=%s isMemberOf:Person=%s\n",
           yes_no(is_kind_of(alice, animal)), yes_no(is_kind_of(alice, Object)),
           yes_no(is_member_of(alice, person)));
    printf("alice description -> %s\n", string_cstr(description(alice)));

    /* --------------------------------------------------------------------- */
    print_section("4. Class and metaclass identities");
    Class person_meta = class_getMetaclass(person);
    printf("send(alice, class) = %s; instance superclass chain: Person -> %s -> %s\n",
           class_getName(send(alice, sel("class"))), class_getName(send(alice, sel("superclass"))),
           class_getName(class_getSuperclass(class_getSuperclass(person))));
    printf("send(Person, class) = %s, send(Person, superclass) = %s\n",
           class_getName(send(person, sel("class"))),
           class_getName(send(person, sel("superclass"))));
    printf("class_getMetaclass(Person) = %s, object_getClass(Person) == metaclass: %s\n",
           class_getName(person_meta), yes_no(object_getClass(person) == person_meta));
    printf("metaclass isa = %s, metaclass superclass = %s\n",
           class_getName(object_getClass(person_meta)),
           class_getName(class_getSuperclass(person_meta)));

    /* --------------------------------------------------------------------- */
    print_section("5. Weak reference: auto-nil when the friend is deallocated");
    id bob = OBJECT_ALLOC(person); /* alloc/new pair shown here with OBJECT_ALLOC + OBJECT_INIT */
    bob = OBJECT_INIT(bob);
    send(bob, sel("setName:"), autorelease(string_from_cstr("Bob")));
    send(alice, sel("setFriend:"), bob);
    printf("friend retainCount (weak does not retain): %llu\n", retain_count(bob));
    id friend = send(alice, sel("friend"));
    printf("weak friend alive: %s\n",
           friend != nil ? string_cstr(send(friend, sel("name"))) : "nil");
    printf("releasing friend...\n");
    release(bob);
    printf("weak friend after release: %s\n",
           send(alice, sel("friend")) == nil ? "nil" : "non-nil");

    /* --------------------------------------------------------------------- */
    print_section("6. Boxing and unboxing numbers");
    id n_int = box_int(42);
    id n_double = box_double(42.0);
    id n_float = box_float(1.5f);
    id n_bool = box_bool(true);
    id n_big = box_llong(-9000000000LL);
    printf("unbox: int=%d double=%.1f float=%.1f bool=%d llong=%lld\n", unbox_int(n_int),
           unbox_double(n_double), (double)unbox_float(n_float), unbox_bool(n_bool) ? 1 : 0,
           unbox_llong(n_big));
    printf("description: int=%s double=%s\n", string_cstr(description(n_int)),
           string_cstr(description(n_double)));
    printf("isEqual: 42 vs 42.0 -> %s, hashes equal -> %s\n", yes_no(equal(n_int, n_double)),
           yes_no(hash(n_int) == hash(n_double)));
    id n_copy = copy(n_int);
    printf("copy shares identity: %s, original retainCount: %llu\n", yes_no(n_copy == n_int),
           retain_count(n_int));
    release(n_copy);
    printf("original retainCount after releasing copy: %llu\n", retain_count(n_int));
    release(n_int);
    release(n_double);
    release(n_float);
    release(n_bool);
    release(n_big);

    /* --------------------------------------------------------------------- */
    print_section("7. String, Array, Dictionary and Null");
    id text = string_from_cstr("Hello");
    append_cstr(text, ", OOP");
    printf("String: \"%s\" length=%llu\n", string_cstr(text),
           (unsigned long long)STRING_LENGTH(text));
    id text_copy = copy(text);
    append_cstr(text, "!");
    printf("String copy isolation: original=\"%s\" copy=\"%s\"\n", string_cstr(text),
           string_cstr(text_copy));
    release(text);
    release(text_copy);

    id array = OBJECT_NEW(Array);
    id elem_str = string_from_cstr("alpha");
    id elem_num = box_int(7);
    ARRAY_ADD_OBJECT(array, elem_str);
    ARRAY_ADD_OBJECT(array, elem_num);
    ARRAY_ADD_OBJECT(array, null());       /* null() returns the Null singleton (+0) */
    (void)ARRAY_OBJECT_AT_INDEX(array, 0); /* native size_t index: boxed/released internally */
    release(elem_str);
    release(elem_num);
    printf("Array count=%llu description=%s\n", (unsigned long long)ARRAY_COUNT(array),
           string_cstr(description(array)));
    id seven = box_int(7);
    printf("Array containsObject:7 -> %s\n", yes_no(ARRAY_CONTAINS_OBJECT(array, seven)));
    release(seven);
    release(array);

    id dict = OBJECT_NEW(Dictionary);
    id key_name = string_from_cstr("name");
    id value = string_from_cstr("Alice");
    DICT_SET_OBJECT_FOR_KEY(dict, value, key_name); /* value first, key second */
    append_cstr(key_name, " (mutated)");
    id key_empty = string_from_cstr("empty");
    DICT_SET_OBJECT_FOR_KEY(dict, null(), key_empty);
    id lookup = string_from_cstr("name");
    id found = DICT_OBJECT_FOR_KEY(dict, lookup); /* +0 borrowed value */
    printf("Dictionary count=%llu objectForKey:\"name\"=%s (original key now \"%s\")\n",
           (unsigned long long)DICT_COUNT(dict), found != nil ? string_cstr(found) : "nil",
           string_cstr(key_name));
    id lookup_empty = string_from_cstr("empty");
    printf("Dictionary \"empty\" value is the Null singleton: %s\n",
           yes_no(DICT_OBJECT_FOR_KEY(dict, lookup_empty) == null()));
    printf("Dictionary description: %s\n", string_cstr(description(dict)));
    id all_keys = DICT_ALL_KEYS(dict); /* +0 autoreleased Array */
    printf("Dictionary allKeys count=%llu: %s\n", (unsigned long long)ARRAY_COUNT(all_keys),
           string_cstr(description(all_keys)));
    printf("Null description: %s\n", string_cstr(description(null())));
    release(key_name);
    release(key_empty);
    release(lookup);
    release(lookup_empty);
    release(value);
    release(dict);

    /* --------------------------------------------------------------------- */
    print_section("8. Manual retain/release/autorelease and nested pools");
    id manual = OBJECT_NEW(person);
    send(manual, sel("setName:"), autorelease(string_from_cstr("Manual")));
    printf("manual retainCount: %llu\n", retain_count(manual));
    retain(manual);
    printf("after retain: %llu\n", retain_count(manual));
    release(manual);
    printf("after release: %llu\n", retain_count(manual));
    autorelease(manual); /* transfers the remaining +1 to the outer pool */
    printf("after autorelease: %llu (released later, when the outer pool drains)\n",
           retain_count(manual));

    /* Nested pool uses its own { ... } block so the inner POOL_NEW shadows the outer one cleanly.
     */
    printf("outer pool alive; entering inner pool...\n");
    {
        POOL_NEW;
        id temp = OBJECT_NEW(person);
        send(temp, sel("setName:"), autorelease(string_from_cstr("Temp")));
        autorelease(temp);
        printf("draining inner pool (Temp's dealloc should print next)...\n");
        POOL_DRAIN;
    }
    printf("inner pool drained; Alice is still alive: %s\n", string_cstr(send(alice, sel("name"))));

    /* --------------------------------------------------------------------- */
    print_section("9. Cleanup: release Alice, then drain the outer pool");
    printf("releasing Alice (caller-owned +1)...\n");
    release(alice);
    printf("draining outer pool (Manual and all autoreleased temporaries)...\n");
    POOL_DRAIN; /* drains the outer pool; safe to leave main with return 0 afterwards */

    printf("\ndemo finished\n");
    return 0;
}
