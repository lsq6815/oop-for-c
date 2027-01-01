/*
 * person_core_demo.c - pure-core end-to-end tour (build target: oop_demo_core).
 *
 * Sugar counterpart: examples/person_sugar_demo.c (target: oop_demo_sugar).
 * Side-by-side diff: git diff --no-index examples/person_core_demo.c examples/person_sugar_demo.c
 *
 * Everything in this file goes through the single public header <oop/oop.h>:
 * the Animal/Person class hierarchy is assembled at runtime from classes,
 * properties, methods and metaclasses, and every object is managed with
 * manual reference counting (retain / release / autorelease / pools).
 *
 * Ownership convention used below:
 *   +1 objects (box_*, string_from_*, alloc/new, copy) are owned by the caller
 *      and are either released explicitly or handed to a pool via -autorelease.
 *   +0 objects returned by ordinary methods are borrowed or already
 *      autoreleased; the caller never releases them.
 */
#include <oop/oop.h>
#include <stdio.h>

/* ------------------------------------------------------------------------- */
/* Small helpers (public API only)                                           */
/* ------------------------------------------------------------------------- */

static id make_pool(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
}

/* Turns a fresh +1 object into a +0 autoreleased object. */
static id ar(id obj) {
    return send(obj, sel("autorelease"));
}

/* Appends a C string to a mutable String through a temporary +1 String. */
static void append_cstr(id string, const char *text) {
    id tmp = string_from_cstr(text);
    send(string, sel("appendString:"), tmp);
    send(tmp, sel("release"));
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
    return ar(string_from_cstr("..."));
}

/* Animal +species: returns a new autoreleased String "Animal". */
static id animal_species(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return ar(string_from_cstr("Animal"));
}

/*
 * Person -speak: overrides Animal's -speak. It calls the superclass
 * implementation, copies the returned String (+1), appends more text and
 * hands the result to the autorelease pool (+0 return, non-owning selector).
 */
static id person_speak(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    id base = sendSuper(self, cmd, sel("speak"));  /* +0 "...", owned by the pool */
    id out = send(base, sel("copy"));              /* +1 independent copy */
    id tail = string_from_cstr(" I am a person."); /* +1 */
    send(out, sel("appendString:"), tail);
    send(tail, sel("release")); /* give up our +1 on the tail */
    return ar(out);             /* pool owns it; caller gets +0 */
}

/* Person -greet: returns a new autoreleased String "Hello, <name>!". */
static id person_greet(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    id name = send(self, sel("name"));    /* +0 borrowed from the property slot */
    id out = string_from_cstr("Hello, "); /* +1 */
    id bang = string_from_cstr("!");      /* +1 */
    send(out, sel("appendString:"), name);
    send(out, sel("appendString:"), bang);
    send(bang, sel("release"));
    return ar(out);
}

/* Person +species: overrides the inherited class method and calls super. */
static id person_species(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    id base = sendSuper(self, cmd, sel("species")); /* +0 "Animal" via Animal's metaclass */
    id out = send(base, sel("copy"));               /* +1 */
    append_cstr(out, " (Person)");
    return ar(out);
}

/* Person -dealloc: prints a line, then chains to the superclass implementation. */
static id person_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    id name = send(self, sel("name")); /* slots are still populated before super runs */
    printf("[dealloc] Person \"%s\"\n", name != nil ? string_cstr(name) : "(no name)");
    return sendSuper(self, cmd, sel("dealloc")); /* Object's -dealloc releases the slots */
}

/* ------------------------------------------------------------------------- */
/* Runtime class assembly                                                    */
/* ------------------------------------------------------------------------- */

/*
 * Animal: base class with a strong "name" property, an instance method
 * -speak and a class method +species. class_finalize() computes the layout
 * (instance size and property slot offsets) and locks the property list.
 */
static Class build_animal(void) {
    Class cls = class_create("Animal", Object);
    (void)class_addProperty(cls, "name", OOP_PROP_STRONG); /* generates name / setName: */
    class_addMethod(cls, sel("speak"), animal_speak, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(cls, sel("species"), animal_species, OOP_OWNERSHIP_AUTO);
    class_finalize(cls);
    return cls;
}

/*
 * Person: subclass of Animal with two extra properties:
 *   "friend" (weak: never retains, auto-nils when the target is deallocated)
 *   "age"    (copy: the setter stores the result of sending -copy to the value)
 * It overrides -speak (using super) and -dealloc (using super), and adds -greet.
 */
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

    /* The outer pool owns every +0 autoreleased object created from here on. */
    id pool = make_pool();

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
    id alice = send(person, sel("new"));       /* +1, caller-owned */
    id alice_name = string_from_cstr("Alice"); /* +1, caller-owned */
    send(alice, sel("setName:"), alice_name);  /* strong setter keeps its own reference */
    printf("name retainCount right after setName: %llu\n",
           unbox_ullong(send(alice_name, sel("retainCount")))); /* caller + property slot */
    send(alice_name, sel("release"));                           /* caller gives up its own +1 */
    printf("Alice.name = %s (retainCount %llu after caller release)\n",
           string_cstr(send(alice, sel("name"))),
           unbox_ullong(send(alice_name, sel("retainCount"))));

    id age = box_int(30);             /* +1, caller-owned */
    send(alice, sel("setAge:"), age); /* copy setter sends -copy and stores the result */
    printf("age retainCount after copy setter: %llu (Number -copy returns self, retained)\n",
           unbox_ullong(send(age, sel("retainCount"))));
    send(age, sel("release")); /* caller's +1 on the boxed value */
    printf("Alice.age = %d\n", unbox_int(send(alice, sel("age"))));

    /* --------------------------------------------------------------------- */
    print_section("3. Instance methods, super dispatch and class methods");
    printf("greet -> %s\n", string_cstr(send(alice, sel("greet"))));
    printf("speak -> %s\n", string_cstr(send(alice, sel("speak"))));
    printf("Animal +species -> %s\n", string_cstr(send(animal, sel("species"))));
    printf("Person +species (inherited from Animal's metaclass) -> %s\n",
           string_cstr(send(person, sel("species"))));

    /* Methods can still be added after finalize and take effect immediately. */
    class_addClassMethod(person, sel("species"), person_species, OOP_OWNERSHIP_AUTO);
    printf("Person +species (overridden, calls super) -> %s\n",
           string_cstr(send(person, sel("species"))));

    printf("alice isKindOf:Animal=%s isKindOf:Object=%s isMemberOf:Person=%s\n",
           yes_no(unbox_bool(send(alice, sel("isKindOf:"), animal))),
           yes_no(unbox_bool(send(alice, sel("isKindOf:"), Object))),
           yes_no(unbox_bool(send(alice, sel("isMemberOf:"), person))));
    printf("alice description -> %s\n", string_cstr(send(alice, sel("description"))));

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
    id bob = send(person, sel("new")); /* +1, caller-owned (also a Person) */
    send(bob, sel("setName:"), ar(string_from_cstr("Bob")));
    send(alice, sel("setFriend:"), bob); /* weak setter: does not retain */
    printf("friend retainCount (weak does not retain): %llu\n",
           unbox_ullong(send(bob, sel("retainCount"))));
    id friend = send(alice, sel("friend"));
    printf("weak friend alive: %s\n",
           friend != nil ? string_cstr(send(friend, sel("name"))) : "nil");
    printf("releasing friend...\n");
    send(bob, sel("release")); /* -dealloc prints; the weak slot becomes nil */
    printf("weak friend after release: %s\n",
           send(alice, sel("friend")) == nil ? "nil" : "non-nil");

    /* --------------------------------------------------------------------- */
    print_section("6. Boxing and unboxing numbers");
    id n_int = box_int(42);              /* +1 */
    id n_double = box_double(42.0);      /* +1 */
    id n_float = box_float(1.5f);        /* +1 */
    id n_bool = box_bool(true);          /* +1 */
    id n_big = box_llong(-9000000000LL); /* +1 */
    printf("unbox: int=%d double=%.1f float=%.1f bool=%d llong=%lld\n", unbox_int(n_int),
           unbox_double(n_double), (double)unbox_float(n_float), unbox_bool(n_bool) ? 1 : 0,
           unbox_llong(n_big));
    printf("description: int=%s double=%s\n", string_cstr(send(n_int, sel("description"))),
           string_cstr(send(n_double, sel("description"))));
    printf("isEqual: 42 vs 42.0 -> %s, hashes equal -> %s\n",
           yes_no(unbox_bool(send(n_int, sel("isEqual:"), n_double))),
           yes_no(unbox_ullong(send(n_int, sel("hash"))) ==
                  unbox_ullong(send(n_double, sel("hash")))));
    id n_copy = send(n_int, sel("copy")); /* +1: Number -copy returns self, retained */
    printf("copy shares identity: %s, original retainCount: %llu\n", yes_no(n_copy == n_int),
           unbox_ullong(send(n_int, sel("retainCount"))));
    send(n_copy, sel("release")); /* drop the copy's +1 */
    printf("original retainCount after releasing copy: %llu\n",
           unbox_ullong(send(n_int, sel("retainCount"))));
    send(n_int, sel("release"));
    send(n_double, sel("release"));
    send(n_float, sel("release"));
    send(n_bool, sel("release"));
    send(n_big, sel("release"));

    /* --------------------------------------------------------------------- */
    print_section("7. String, Array, Dictionary and Null");
    id text = string_from_cstr("Hello"); /* +1 */
    append_cstr(text, ", OOP");
    printf("String: \"%s\" length=%llu\n", string_cstr(text),
           unbox_ullong(send(text, sel("length"))));
    id text_copy = send(text, sel("copy")); /* +1 independent copy */
    append_cstr(text, "!");
    printf("String copy isolation: original=\"%s\" copy=\"%s\"\n", string_cstr(text),
           string_cstr(text_copy));
    send(text, sel("release"));
    send(text_copy, sel("release"));

    id array = send(Array, sel("new"));       /* +1 */
    id elem_str = string_from_cstr("alpha");  /* +1 */
    id elem_num = box_int(7);                 /* +1 */
    send(array, sel("addObject:"), elem_str); /* Array retains its own references */
    send(array, sel("addObject:"), elem_num);
    send(array, sel("addObject:"), null_object()); /* Null is the boxed-nil placeholder */
    send(elem_str, sel("release"));
    send(elem_num, sel("release"));
    printf("Array count=%llu description=%s\n", unbox_ullong(send(array, sel("count"))),
           string_cstr(send(array, sel("description"))));
    id seven = box_int(7); /* +1 */
    printf("Array containsObject:7 -> %s\n",
           yes_no(unbox_bool(send(array, sel("containsObject:"), seven))));
    send(seven, sel("release"));
    send(array, sel("release"));

    id dict = send(Dictionary, sel("new"));                /* +1 */
    id key_name = string_from_cstr("name");                /* +1 mutable caller key */
    id value = string_from_cstr("Alice");                  /* +1 */
    send(dict, sel("setObject:forKey:"), value, key_name); /* stores a private -copy of key */
    append_cstr(key_name, " (mutated)");      /* mutating the original key must not affect lookup */
    id key_empty = string_from_cstr("empty"); /* +1 */
    send(dict, sel("setObject:forKey:"), null_object(), key_empty); /* Null as boxed nil value */
    id lookup = string_from_cstr("name");                           /* +1 */
    id found = send(dict, sel("objectForKey:"), lookup);            /* +0 borrowed value */
    printf("Dictionary count=%llu objectForKey:\"name\"=%s (original key now \"%s\")\n",
           unbox_ullong(send(dict, sel("count"))), found != nil ? string_cstr(found) : "nil",
           string_cstr(key_name));
    id lookup_empty = string_from_cstr("empty"); /* +1 */
    printf("Dictionary \"empty\" value is the Null singleton: %s\n",
           yes_no(send(dict, sel("objectForKey:"), lookup_empty) == null_object()));
    printf("Dictionary description: %s\n", string_cstr(send(dict, sel("description"))));
    id all_keys = send(dict, sel("allKeys")); /* +0 autoreleased Array of retained keys */
    printf("Dictionary allKeys count=%llu: %s\n", unbox_ullong(send(all_keys, sel("count"))),
           string_cstr(send(all_keys, sel("description"))));
    printf("Null description: %s\n", string_cstr(send(null_object(), sel("description"))));
    send(key_name, sel("release"));
    send(key_empty, sel("release"));
    send(lookup, sel("release"));
    send(lookup_empty, sel("release"));
    send(value, sel("release")); /* dict holds its own retain until released below */
    send(dict, sel("release"));

    /* --------------------------------------------------------------------- */
    print_section("8. Manual retain/release/autorelease and nested pools");
    id manual = send(person, sel("new")); /* +1, caller-owned */
    send(manual, sel("setName:"), ar(string_from_cstr("Manual")));
    printf("manual retainCount: %llu\n", unbox_ullong(send(manual, sel("retainCount"))));
    send(manual, sel("retain"));
    printf("after retain: %llu\n", unbox_ullong(send(manual, sel("retainCount"))));
    send(manual, sel("release"));
    printf("after release: %llu\n", unbox_ullong(send(manual, sel("retainCount"))));
    send(manual, sel("autorelease")); /* transfers the remaining +1 to the outer pool */
    printf("after autorelease: %llu (released later, when the outer pool drains)\n",
           unbox_ullong(send(manual, sel("retainCount"))));

    id inner = make_pool(); /* nested inside the outer pool */
    printf("outer pool alive; entering inner pool...\n");
    id temp = send(person, sel("new")); /* +1 owned by this function */
    send(temp, sel("setName:"), ar(string_from_cstr("Temp")));
    send(temp, sel("autorelease")); /* now owned by the inner pool */
    printf("draining inner pool (Temp's dealloc should print next)...\n");
    send(inner, sel("drain")); /* Temp's -dealloc -> super -> Object slot cleanup */
    printf("inner pool drained; Alice is still alive: %s\n", string_cstr(send(alice, sel("name"))));

    /* --------------------------------------------------------------------- */
    print_section("9. Cleanup: release Alice, then drain the outer pool");
    printf("releasing Alice (caller-owned +1)...\n");
    send(alice, sel("release")); /* Alice's -dealloc prints here */
    printf("draining outer pool (Manual and all autoreleased temporaries)...\n");
    send(pool, sel("drain")); /* Manual's -dealloc prints here */

    printf("\ndemo finished\n");
    return 0;
}
