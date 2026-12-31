/*
 * Independent black-box acceptance tests for the OOP-for-C runtime.
 * Uses only the public API declared in the design document (sections 6.4.1,
 * 6.8, class globals, and public macros).
 */
#include "oop/oop.h"
#include "test_harness.h"

#include <limits.h>
#include <stdbool.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Shared helpers                                                      */
/* ------------------------------------------------------------------ */

static int g_qa_deallocs;

static id qa_counting_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    g_qa_deallocs++;
    return sendSuper(self, cmd, sel("dealloc"));
}

static Class qa_tracked_class(const char *name) {
    Class c = class_create(name, Object);
    class_addMethod(c, sel("dealloc"), qa_counting_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}

static int qa_num_eq(id a, id b) {
    return unbox_bool(send(a, sel("isEqual:"), b));
}

static unsigned long long qa_num_hash(id a) {
    return unbox_ullong(send(a, sel("hash")));
}

static int qa_arr_count(id a) {
    return (int)unbox_ullong(send(a, sel("count")));
}

static int qa_dict_count(id d) {
    return (int)unbox_ullong(send(d, sel("count")));
}

static int qa_bool(id obj, SEL op, id arg) {
    return unbox_bool(send(obj, op, arg));
}

static void qa_set(id d, id v, id k) {
    (void)send(d, sel("setObject:forKey:"), v, k);
}

static unsigned long long qa_str_len(id s) {
    return unbox_ullong(send(s, sel("length")));
}

static int qa_str_eq(id a, id b) {
    return unbox_bool(send(a, sel("isEqual:"), b));
}

static unsigned long long qa_str_hash(id s) {
    return unbox_ullong(send(s, sel("hash")));
}

static long long qa_byte_at_c(id s, int i) {
    id idx = box_int(i);
    id r = send(s, sel("byteAt:"), idx);
    long long v = unbox_int(r);
    send(idx, sel("release"));
    return v;
}

/* ------------------------------------------------------------------ */
/* 1. Class/meta class graph, instance & class methods, super chain    */
/* ------------------------------------------------------------------ */

static Class g_qa_sup_base, g_qa_sup_mid, g_qa_sup_leaf;

static id qa_sup_label_base(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)args;
    (void)argc;
    TEST_ASSERT_PTR_EQ(method_getOwner(cmd), g_qa_sup_base);
    TEST_ASSERT_PTR_EQ(method_getName(cmd), sel("label"));
    return Object;
}

static id qa_sup_label_mid(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    TEST_ASSERT_PTR_EQ(method_getOwner(cmd), g_qa_sup_mid);
    return sendSuper(self, cmd, sel("label"));
}

static id qa_sup_label_leaf(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    TEST_ASSERT_PTR_EQ(method_getOwner(cmd), g_qa_sup_leaf);
    return sendSuper(self, cmd, sel("label"));
}

static id qa_sup_pick_base(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    TEST_ASSERT_INT_EQ(argc, 2);
    TEST_ASSERT_PTR_EQ(method_getOwner(cmd), class_getMetaclass(g_qa_sup_base));
    return args[1];
}

static id qa_sup_pick_mid(id self, Method cmd, const id *args, size_t argc) {
    TEST_ASSERT_INT_EQ(argc, 2);
    TEST_ASSERT_PTR_EQ(method_getOwner(cmd), class_getMetaclass(g_qa_sup_mid));
    return sendSuper(self, cmd, sel("pick:also:"), args[0], args[1]);
}

static id qa_sup_pick_leaf(id self, Method cmd, const id *args, size_t argc) {
    TEST_ASSERT_INT_EQ(argc, 2);
    TEST_ASSERT_PTR_EQ(method_getOwner(cmd), class_getMetaclass(g_qa_sup_leaf));
    return sendSuper(self, cmd, sel("pick:also:"), args[0], args[1]);
}

static id qa_sup_class_label(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)args;
    (void)argc;
    TEST_ASSERT_PTR_EQ(method_getOwner(cmd), class_getMetaclass(g_qa_sup_base));
    return g_qa_sup_mid;
}

static void qa_class_super_chain_and_dispatch(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));

    g_qa_sup_base = class_create("TQASupBase", Object);
    g_qa_sup_mid = class_create("TQASupMid", g_qa_sup_base);
    g_qa_sup_leaf = class_create("TQASupLeaf", g_qa_sup_mid);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(g_qa_sup_leaf), g_qa_sup_mid);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(g_qa_sup_mid), g_qa_sup_base);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(g_qa_sup_base), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(class_getMetaclass(g_qa_sup_leaf)),
                       class_getMetaclass(g_qa_sup_mid));
    TEST_ASSERT_PTR_EQ(object_getClass(g_qa_sup_leaf), class_getMetaclass(g_qa_sup_leaf));
    TEST_ASSERT(strcmp(class_getName(g_qa_sup_leaf), "TQASupLeaf") == 0);
    TEST_ASSERT(strcmp(class_getName(class_getMetaclass(g_qa_sup_leaf)), "TQASupLeafMeta") == 0);

    class_addMethod(g_qa_sup_base, sel("label"), qa_sup_label_base, OOP_OWNERSHIP_AUTO);
    class_addMethod(g_qa_sup_mid, sel("label"), qa_sup_label_mid, OOP_OWNERSHIP_AUTO);
    class_addMethod(g_qa_sup_leaf, sel("label"), qa_sup_label_leaf, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_qa_sup_base, sel("pick:also:"), qa_sup_pick_base, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_qa_sup_mid, sel("pick:also:"), qa_sup_pick_mid, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_qa_sup_leaf, sel("pick:also:"), qa_sup_pick_leaf, OOP_OWNERSHIP_AUTO);
    /* Same selector "label" also exists as a class method on the base metaclass. */
    class_addClassMethod(g_qa_sup_base, sel("label"), qa_sup_class_label, OOP_OWNERSHIP_AUTO);

    TEST_ASSERT_PTR_EQ(method_getOwner(class_getMethod(g_qa_sup_leaf, sel("label"))),
                       g_qa_sup_leaf);
    TEST_ASSERT_PTR_EQ(method_getOwner(class_getMethod(g_qa_sup_base, sel("label"))),
                       g_qa_sup_base);
    TEST_ASSERT_PTR_EQ(
        method_getOwner(class_getMethod(class_getMetaclass(g_qa_sup_base), sel("label"))),
        class_getMetaclass(g_qa_sup_base));
    TEST_ASSERT_PTR_EQ(
        method_getOwner(class_getMethod(class_getMetaclass(g_qa_sup_leaf), sel("pick:also:"))),
        class_getMetaclass(g_qa_sup_leaf));
    /* Class methods live on metaclasses, not on the instance class chain. */
    TEST_ASSERT(class_getMethod(g_qa_sup_leaf, sel("pick:also:")) == nil);
    TEST_ASSERT(class_getMethod(g_qa_sup_leaf, sel("absent")) == nil);
    TEST_ASSERT(class_getMethodImplementation(g_qa_sup_leaf, sel("absent")) == NULL);
    TEST_ASSERT(method_getImplementation(class_getMethod(g_qa_sup_base, sel("label"))) ==
                qa_sup_label_base);
    TEST_ASSERT(method_getImplementation(class_getMethod(g_qa_sup_leaf, sel("label"))) ==
                qa_sup_label_leaf);

    id b = send(g_qa_sup_base, sel("new"));
    id m = send(g_qa_sup_mid, sel("new"));
    id l = send(g_qa_sup_leaf, sel("new"));
    TEST_ASSERT_PTR_EQ(send(b, sel("label")), Object);
    TEST_ASSERT_PTR_EQ(send(m, sel("label")), Object);
    TEST_ASSERT_PTR_EQ(send(l, sel("label")), Object);

    TEST_ASSERT_PTR_EQ(send(g_qa_sup_base, sel("pick:also:"), g_qa_sup_base, g_qa_sup_leaf),
                       g_qa_sup_leaf);
    TEST_ASSERT_PTR_EQ(send(g_qa_sup_mid, sel("pick:also:"), g_qa_sup_base, g_qa_sup_leaf),
                       g_qa_sup_leaf);
    TEST_ASSERT_PTR_EQ(send(g_qa_sup_leaf, sel("pick:also:"), g_qa_sup_base, g_qa_sup_leaf),
                       g_qa_sup_leaf);

    TEST_ASSERT_PTR_EQ(send(g_qa_sup_base, sel("label")), g_qa_sup_mid);
    TEST_ASSERT_PTR_EQ(send(g_qa_sup_leaf, sel("label")),
                       g_qa_sup_mid); /* inherited class method */

    TEST_ASSERT(unbox_bool(send(l, sel("respondsToSelector:"), sel("label"))));
    TEST_ASSERT(!unbox_bool(send(l, sel("respondsToSelector:"), sel("pick:also:"))));
    TEST_ASSERT(unbox_bool(send(g_qa_sup_leaf, sel("respondsToSelector:"), sel("pick:also:"))));
    TEST_ASSERT(unbox_bool(send(g_qa_sup_leaf, sel("respondsToSelector:"), sel("label"))));

    send(b, sel("release"));
    send(m, sel("release"));
    send(l, sel("release"));
    send(pool, sel("drain"));
}

/* ------------------------------------------------------------------ */
/* 2. Properties: strong / weak / copy / assign                        */
/* ------------------------------------------------------------------ */

static void qa_runtime_properties_strong_weak_copy(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    g_qa_deallocs = 0;
    Class tracked = qa_tracked_class("TQATrackProp");
    Class holder = class_create("TQAPropHolder", Object);
    Property pItem = class_addProperty(holder, "item", OOP_PROP_STRONG);
    Property pBuddy = class_addProperty(holder, "buddy", OOP_PROP_WEAK);
    Property pTitle = class_addProperty(holder, "title", OOP_PROP_COPY);
    Property pRaw = class_addProperty(holder, "raw", OOP_PROP_ASSIGN);
    TEST_ASSERT(pItem != nil && pBuddy != nil && pTitle != nil && pRaw != nil);
    TEST_ASSERT(strcmp(property_getName(pItem), "item") == 0);
    TEST_ASSERT_INT_EQ(property_getAttributes(pItem), OOP_PROP_STRONG);
    TEST_ASSERT_INT_EQ(property_getAttributes(pBuddy), OOP_PROP_WEAK);
    TEST_ASSERT_INT_EQ(property_getAttributes(pTitle), OOP_PROP_COPY);
    TEST_ASSERT_INT_EQ(property_getAttributes(pRaw), OOP_PROP_ASSIGN);
    TEST_ASSERT_PTR_EQ(property_getGetter(pItem), class_getMethod(holder, sel("item")));
    TEST_ASSERT_PTR_EQ(property_getSetter(pItem), class_getMethod(holder, sel("setItem:")));
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getGetter(pItem)), 0);
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getSetter(pItem)), 0);
    TEST_ASSERT_PTR_EQ(object_getClass(pItem), PropertyClass);
    TEST_ASSERT_PTR_EQ(class_getProperty(holder, "buddy"), pBuddy);
    class_finalize(holder);
    TEST_ASSERT(property_getOffset(pItem) > 0);

    id h = send(holder, sel("new"));

    /* strong: setter retains its own reference; caller's +1 is independent */
    id t1 = send(tracked, sel("new"));
    send(h, sel("setItem:"), t1);
    TEST_ASSERT_PTR_EQ(send(h, sel("item")), t1);
    TEST_ASSERT(unbox_ullong(send(t1, sel("retainCount"))) == 2ULL);
    send(t1, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 0);
    TEST_ASSERT_PTR_EQ(send(h, sel("item")), t1);
    send(h, sel("setItem:"), t1); /* same pointer again: no-op */
    TEST_ASSERT(unbox_ullong(send(t1, sel("retainCount"))) == 1ULL);
    id t2 = send(tracked, sel("new"));
    send(h, sel("setItem:"), t2);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 1);
    TEST_ASSERT_PTR_EQ(send(h, sel("item")), t2);
    send(t2, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 1);
    send(h, sel("setItem:"), nil);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 2);
    TEST_ASSERT_PTR_EQ(send(h, sel("item")), nil);

    /* weak: does not retain; target destruction zeroes the slot */
    id t3 = send(tracked, sel("new"));
    send(h, sel("setBuddy:"), t3);
    TEST_ASSERT_PTR_EQ(send(h, sel("buddy")), t3);
    TEST_ASSERT(unbox_ullong(send(t3, sel("retainCount"))) == 1ULL);
    send(h, sel("setBuddy:"), t3);
    TEST_ASSERT_PTR_EQ(send(h, sel("buddy")), t3);
    send(h, sel("setBuddy:"), nil);
    TEST_ASSERT_PTR_EQ(send(h, sel("buddy")), nil);
    send(h, sel("setBuddy:"), t3);
    send(t3, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 3);
    TEST_ASSERT_PTR_EQ(send(h, sel("buddy")), nil);
    id t4 = send(tracked, sel("new"));
    id t5 = send(tracked, sel("new"));
    send(h, sel("setBuddy:"), t4);
    send(h, sel("setBuddy:"), t5);
    TEST_ASSERT_PTR_EQ(send(h, sel("buddy")), t5);
    send(t4, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 4);
    TEST_ASSERT_PTR_EQ(send(h, sel("buddy")), t5);
    send(t5, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 5);
    TEST_ASSERT_PTR_EQ(send(h, sel("buddy")), nil);

    /* copy: setter stores an independent snapshot produced by -copy */
    id s = string_from_cstr("hello");
    id s2 = string_from_cstr("world");
    id bang = string_from_cstr("!");
    send(h, sel("setTitle:"), s);
    send(s, sel("appendString:"), bang);
    id got = send(h, sel("title"));
    TEST_ASSERT(got != s);
    TEST_ASSERT(strcmp(string_cstr(got), "hello") == 0);
    send(h, sel("setTitle:"), s2);
    got = send(h, sel("title"));
    TEST_ASSERT(got != s2);
    TEST_ASSERT(strcmp(string_cstr(got), "world") == 0);
    send(h, sel("setTitle:"), s2); /* replace current copy with a fresh copy */
    got = send(h, sel("title"));
    TEST_ASSERT(got != s2);
    TEST_ASSERT(strcmp(string_cstr(got), "world") == 0);
    send(h, sel("setTitle:"), nil);
    TEST_ASSERT_PTR_EQ(send(h, sel("title")), nil);
    send(s, sel("release"));
    send(s2, sel("release"));
    send(bang, sel("release"));

    /* assign: no retain, and holder dealloc must not release the slot */
    id n = send(tracked, sel("new"));
    send(h, sel("setRaw:"), n);
    TEST_ASSERT_PTR_EQ(send(h, sel("raw")), n);
    TEST_ASSERT(unbox_ullong(send(n, sel("retainCount"))) == 1ULL);
    send(h, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 5);
    send(n, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 6);

    /* holder destruction unlinks a live weak target without touching it */
    id h2 = send(holder, sel("new"));
    id tw = send(tracked, sel("new"));
    send(h2, sel("setBuddy:"), tw);
    send(h2, sel("release"));
    send(tw, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 7);

    send(pool, sel("drain"));
}

/* ------------------------------------------------------------------ */
/* 3. MRC, nested autorelease pools, immortal objects                  */
/* ------------------------------------------------------------------ */

static void qa_mrc_nested_pools_and_immortal(void) {
    oop_runtime_init();
    g_qa_deallocs = 0;
    Class k = qa_tracked_class("TQAPoolObj");

    id outer = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    id o = send(k, sel("new"));
    TEST_ASSERT(unbox_ullong(send(o, sel("retainCount"))) == 1ULL);
    TEST_ASSERT_PTR_EQ(send(o, sel("retain")), o);
    TEST_ASSERT(unbox_ullong(send(o, sel("retainCount"))) == 2ULL);
    TEST_ASSERT_PTR_EQ(send(o, sel("release")), nil);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 0);
    TEST_ASSERT(unbox_ullong(send(o, sel("retainCount"))) == 1ULL);
    TEST_ASSERT_PTR_EQ(send(o, sel("release")), nil);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 1);

    id a = send(k, sel("new"));
    TEST_ASSERT_PTR_EQ(send(a, sel("autorelease")), a);
    id inner = send(AutoreleasePool, sel("new")); /* +new works for pools too */
    id b = send(k, sel("new"));
    send(b, sel("autorelease"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 1);
    TEST_ASSERT_PTR_EQ(send(inner, sel("drain")), nil);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 2); /* only b was in the inner pool */
    TEST_ASSERT_PTR_EQ(send(outer, sel("drain")), nil);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 3); /* a was in the outer pool */

    /* Immortal objects: retain/release are no-ops and retainCount is ULLONG_MAX. */
    id p3 = send(AutoreleasePool, sel("new"));
    TEST_ASSERT_PTR_EQ(send((id)Object, sel("retain")), Object);
    TEST_ASSERT_PTR_EQ(send((id)Object, sel("release")), nil);
    TEST_ASSERT(unbox_ullong(send((id)Object, sel("retainCount"))) == ULLONG_MAX);
    Class tmp = class_create("TQAImmortal", Object);
    TEST_ASSERT_PTR_EQ(send(tmp, sel("retain")), tmp);
    TEST_ASSERT_PTR_EQ(send(tmp, sel("release")), nil);
    TEST_ASSERT(unbox_ullong(send(tmp, sel("retainCount"))) == ULLONG_MAX);
    TEST_ASSERT_PTR_EQ(send(null_object(), sel("retain")), null_object());
    TEST_ASSERT_PTR_EQ(send(null_object(), sel("release")), nil);
    TEST_ASSERT(unbox_ullong(send(null_object(), sel("retainCount"))) == ULLONG_MAX);
    send(p3, sel("drain"));
}

/* ------------------------------------------------------------------ */
/* 4. send(nil, ...) and wide argument lists (16 and 17 arguments)     */
/* ------------------------------------------------------------------ */

static id qa_arg16(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    TEST_ASSERT_INT_EQ(argc, 16);
    TEST_ASSERT_PTR_EQ(method_getName(cmd),
                       sel("a1:a2:a3:a4:a5:a6:a7:a8:a9:a10:a11:a12:a13:a14:a15:a16:"));
    TEST_ASSERT_PTR_EQ(args[0], Object);
    TEST_ASSERT_PTR_EQ(args[15], String);
    return args[14];
}

static id qa_arg17(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    TEST_ASSERT_INT_EQ(argc, 17);
    TEST_ASSERT_PTR_EQ(method_getName(cmd),
                       sel("x1:x2:x3:x4:x5:x6:x7:x8:x9:x10:x11:x12:x13:x14:x15:x16:x17:"));
    TEST_ASSERT_PTR_EQ(args[0], Object);
    TEST_ASSERT_PTR_EQ(args[8], Array);
    TEST_ASSERT_PTR_EQ(args[15], Dictionary);
    TEST_ASSERT_PTR_EQ(args[16], String);
    return args[15];
}

static void qa_send_nil_and_wide_arity(void) {
    oop_runtime_init();
    Class c = class_create("TQAMany", Object);
    class_addClassMethod(c, sel("a1:a2:a3:a4:a5:a6:a7:a8:a9:a10:a11:a12:a13:a14:a15:a16:"),
                         qa_arg16, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(c, sel("x1:x2:x3:x4:x5:x6:x7:x8:x9:x10:x11:x12:x13:x14:x15:x16:x17:"),
                         qa_arg17, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_INT_EQ(sel_getArity(sel("a1:a2:a3:a4:a5:a6:a7:a8:a9:a10:a11:a12:a13:a14:a15:a16:")),
                       16);
    TEST_ASSERT_INT_EQ(
        sel_getArity(sel("x1:x2:x3:x4:x5:x6:x7:x8:x9:x10:x11:x12:x13:x14:x15:x16:x17:")), 17);

    /* nil receiver short-circuits before selector lookup (even for unknown selectors). */
    TEST_ASSERT_PTR_EQ(send(nil, sel("totallyUnknown:selector:withArgs:"), Object, String), nil);
    TEST_ASSERT_PTR_EQ(send(nil, nil), nil);

    id r16 = send(c, sel("a1:a2:a3:a4:a5:a6:a7:a8:a9:a10:a11:a12:a13:a14:a15:a16:"), Object, Number,
                  Value, Pointer, Null, String, Array, Dictionary, Object, Number, Value, Pointer,
                  Null, String, Pointer, String);
    TEST_ASSERT_PTR_EQ(r16, Pointer);

    id r17 = send(c, sel("x1:x2:x3:x4:x5:x6:x7:x8:x9:x10:x11:x12:x13:x14:x15:x16:x17:"), Object,
                  Number, Value, Pointer, Null, String, Array, Dictionary, Array, Object, Number,
                  Value, Pointer, Null, String, Dictionary, String);
    TEST_ASSERT_PTR_EQ(r17, Dictionary);
}

/* ------------------------------------------------------------------ */
/* 5. Number: cross-type equality/hash and conversions                 */
/* ------------------------------------------------------------------ */

static void qa_number_cross_type_equality(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));

    id i1 = box_int(1);
    id c0 = box_int(0);
    id ones[6];
    ones[0] = box_double(1.0);
    ones[1] = box_float(1.0f);
    ones[2] = box_bool(true);
    ones[3] = box_uint(1);
    ones[4] = box_llong(1);
    ones[5] = box_ullong(1);
    unsigned long long h1 = qa_num_hash(i1);
    for (int i = 0; i < 6; i++) {
        TEST_ASSERT(qa_num_eq(i1, ones[i]));
        TEST_ASSERT(qa_num_eq(ones[i], i1));
        TEST_ASSERT(qa_num_hash(ones[i]) == h1);
    }
    TEST_ASSERT(unbox_bool(send(i1, sel("isKindOf:"), Value)));

    id nz = box_double(-0.0);
    id d0 = box_double(0.0);
    TEST_ASSERT(qa_num_eq(nz, c0));
    TEST_ASSERT(qa_num_eq(c0, nz));
    TEST_ASSERT(qa_num_eq(nz, d0));
    TEST_ASSERT(qa_num_hash(nz) == qa_num_hash(c0));
    TEST_ASSERT(qa_num_hash(nz) == qa_num_hash(d0));

    id big = box_llong(9007199254740993LL);   /* 2^53 + 1 */
    id dbig = box_double(9007199254740992.0); /* 2^53 */
    TEST_ASSERT(!qa_num_eq(big, dbig));
    TEST_ASSERT(!qa_num_eq(dbig, big));

    id u63 = box_ullong(9223372036854775808ULL); /* 2^63 */
    id d63 = box_double(9223372036854775808.0);
    TEST_ASSERT(qa_num_eq(u63, d63));
    TEST_ASSERT(qa_num_eq(d63, u63));
    TEST_ASSERT(qa_num_hash(u63) == qa_num_hash(d63));

    id llmin = box_llong(LLONG_MIN);
    id dllmin = box_double(-9223372036854775808.0);
    TEST_ASSERT(qa_num_eq(llmin, dllmin));
    TEST_ASSERT(qa_num_hash(llmin) == qa_num_hash(dllmin));

    id umax = box_ullong(ULLONG_MAX);
    id neg1 = box_llong(-1);
    id d2p64 = box_double(18446744073709551616.0); /* 2^64: outside ULLONG range */
    TEST_ASSERT(!qa_num_eq(umax, neg1));
    TEST_ASSERT(!qa_num_eq(neg1, umax));
    TEST_ASSERT(!qa_num_eq(umax, d2p64));
    TEST_ASSERT(!qa_num_eq(d2p64, umax));

    volatile double zero = 0.0;
    double nan = zero / zero;
    double inf = 1.0 / zero;
    id nnan = box_double(nan);
    id dinf = box_double(inf);
    TEST_ASSERT(!qa_num_eq(nnan, nnan));
    TEST_ASSERT(!qa_num_eq(nnan, c0));
    TEST_ASSERT(!qa_num_eq(nnan, i1));
    TEST_ASSERT(!qa_num_eq(dinf, umax));
    TEST_ASSERT(!qa_num_eq(dinf, llmin));
    TEST_ASSERT(!qa_num_eq(i1, nil));
    TEST_ASSERT(!qa_num_eq(i1, String));
    TEST_ASSERT(!qa_num_eq(i1, null_object()));

    id t = box_double(-0.5);
    TEST_ASSERT(unbox_bool(t) == true);
    send(t, sel("release"));
    t = box_double(0.0);
    TEST_ASSERT(unbox_bool(t) == false);
    send(t, sel("release"));
    t = box_ullong(ULLONG_MAX);
    TEST_ASSERT(unbox_bool(t) == true);
    send(t, sel("release"));
    t = box_float(0.5f);
    TEST_ASSERT(unbox_double(t) == 0.5);
    send(t, sel("release"));
    t = box_uint(0xFFFFFFFFu);
    TEST_ASSERT(unbox_llong(t) == 4294967295LL);
    send(t, sel("release"));
    t = box_double(-3.9);
    TEST_ASSERT_INT_EQ(unbox_int(t), -3);
    send(t, sel("release"));
    t = box_double(-0.5);
    TEST_ASSERT(unbox_uint(t) == 0u);
    send(t, sel("release"));
    t = box_double(1e300);
    TEST_ASSERT_INT_EQ(unbox_int(t), INT_MAX);
    send(t, sel("release"));
    t = box_double(-1e300);
    TEST_ASSERT(unbox_ullong(t) == 0ULL);
    send(t, sel("release"));

    id cp = send(i1, sel("copy"));
    TEST_ASSERT_PTR_EQ(cp, i1);
    TEST_ASSERT(unbox_ullong(send(i1, sel("retainCount"))) == 2ULL);
    send(cp, sel("release"));
    TEST_ASSERT(unbox_ullong(send(i1, sel("retainCount"))) == 1ULL);

    send(i1, sel("release"));
    send(c0, sel("release"));
    for (int i = 0; i < 6; i++)
        send(ones[i], sel("release"));
    send(nz, sel("release"));
    send(d0, sel("release"));
    send(big, sel("release"));
    send(dbig, sel("release"));
    send(u63, sel("release"));
    send(d63, sel("release"));
    send(llmin, sel("release"));
    send(dllmin, sel("release"));
    send(umax, sel("release"));
    send(neg1, sel("release"));
    send(d2p64, sel("release"));
    send(nnan, sel("release"));
    send(dinf, sel("release"));
    send(pool, sel("drain"));
}

/* ------------------------------------------------------------------ */
/* 6. String: embedded NUL, self-append growth, copy independence      */
/* ------------------------------------------------------------------ */

static void qa_string_bytes_self_append_copy(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    static const char pat[5] = {'a', 0, 'b', 0, 'c'};

    id raw = string_from_bytes(pat, 5);
    TEST_ASSERT_INT_EQ(qa_str_len(raw), 5);
    TEST_ASSERT(strcmp(string_cstr(raw), "a") == 0);
    for (int i = 0; i < 5; i++)
        TEST_ASSERT_INT_EQ(qa_byte_at_c(raw, i), pat[i]);

    id same = string_from_bytes(pat, 5);
    TEST_ASSERT(qa_str_eq(raw, same));
    TEST_ASSERT(qa_str_hash(raw) == qa_str_hash(same));
    id prefix = string_from_bytes(pat, 3); /* "a\0b" */
    id differ = string_from_bytes("a\0b\0d", 5);
    id one = box_int(1);
    TEST_ASSERT(!qa_str_eq(raw, prefix));
    TEST_ASSERT(!qa_str_eq(raw, differ));
    TEST_ASSERT(!qa_str_eq(raw, nil));
    TEST_ASSERT(!qa_str_eq(raw, one));
    send(prefix, sel("release"));
    send(differ, sel("release"));

    id cp = send(raw, sel("copy")); /* +1 independent copy */
    TEST_ASSERT(cp != raw);
    TEST_ASSERT(qa_str_eq(cp, raw));
    TEST_ASSERT(qa_str_hash(cp) == qa_str_hash(raw));
    TEST_ASSERT_PTR_EQ(send(cp, sel("description")), cp); /* String description borrows self */

    /* Self-append across embedded NUL bytes forces growth and must use the new buffer. */
    TEST_ASSERT_PTR_EQ(send(raw, sel("appendString:"), raw), nil);
    TEST_ASSERT_INT_EQ(qa_str_len(raw), 10);
    for (int i = 0; i < 10; i++)
        TEST_ASSERT_INT_EQ(qa_byte_at_c(raw, i), pat[i % 5]);
    TEST_ASSERT_INT_EQ(qa_str_len(cp), 5); /* copy unaffected by growing original */
    for (int i = 0; i < 5; i++)
        TEST_ASSERT_INT_EQ(qa_byte_at_c(cp, i), pat[i]);
    TEST_ASSERT(qa_str_eq(cp, same));
    send(same, sel("release"));

    id z = string_from_cstr("Z");
    send(raw, sel("appendString:"), z);
    send(z, sel("release"));
    TEST_ASSERT_INT_EQ(qa_str_len(raw), 11);
    TEST_ASSERT_INT_EQ(qa_byte_at_c(raw, 10), 'Z');
    TEST_ASSERT_INT_EQ(qa_str_len(cp), 5);

    id empty = send(send(String, sel("alloc")), sel("init"));
    TEST_ASSERT_INT_EQ(qa_str_len(empty), 0);
    TEST_ASSERT(strcmp(string_cstr(empty), "") == 0);
    TEST_ASSERT_PTR_EQ(send(empty, sel("appendString:"), empty), nil);
    TEST_ASSERT_INT_EQ(qa_str_len(empty), 0);
    TEST_ASSERT_PTR_EQ(send(empty, sel("appendString:"), raw), nil);
    TEST_ASSERT_INT_EQ(qa_str_len(empty), 11);
    TEST_ASSERT(qa_str_eq(empty, raw));
    TEST_ASSERT(qa_str_hash(empty) == qa_str_hash(raw));
    TEST_ASSERT(strcmp(string_cstr(empty), "a") == 0);

    /* Mathematical integer doubles are valid Number indices. */
    id didx = box_double(1.0);
    TEST_ASSERT_INT_EQ(unbox_int(send(raw, sel("byteAt:"), didx)), 0);
    send(didx, sel("release"));

    send(raw, sel("release"));
    send(cp, sel("release"));
    send(empty, sel("release"));
    send(one, sel("release"));
    send(pool, sel("drain"));
}

/* ------------------------------------------------------------------ */
/* 7. Containers: Null boxing nil, dict key copy isolation, overwrite  */
/* ------------------------------------------------------------------ */

static void qa_containers_null_and_dict_keys(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    g_qa_deallocs = 0;
    Class tracked = qa_tracked_class("TQAContTracked");

    /* ---- Array ---- */
    id idx0 = box_int(0);
    id idx1 = box_int(1);
    id arr = send(Array, sel("new"));
    TEST_ASSERT_INT_EQ(qa_arr_count(arr), 0);
    send(arr, sel("addObject:"), null_object()); /* Null stands in for nil */
    TEST_ASSERT_INT_EQ(qa_arr_count(arr), 1);
    TEST_ASSERT_PTR_EQ(send(arr, sel("objectAtIndex:"), idx0), null_object());
    id arrCopy = send(arr, sel("copy"));
    TEST_ASSERT(arrCopy != arr);
    TEST_ASSERT(qa_bool(arr, sel("isEqual:"), arrCopy));
    TEST_ASSERT(qa_num_hash(arr) == qa_num_hash(arrCopy));
    send(arrCopy, sel("release"));

    id t1 = send(tracked, sel("new"));
    send(arr, sel("addObject:"), t1);
    TEST_ASSERT_INT_EQ(qa_arr_count(arr), 2);
    TEST_ASSERT_PTR_EQ(send(arr, sel("objectAtIndex:"), idx1), t1);
    send(t1, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 0);                         /* array keeps t1 alive */
    send(arr, sel("replaceObjectAtIndex:withObject:"), idx1, t1); /* same element */
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 0);
    id t2 = send(tracked, sel("new"));
    send(arr, sel("replaceObjectAtIndex:withObject:"), idx1, t2);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 1); /* old t1 released */
    TEST_ASSERT_PTR_EQ(send(arr, sel("objectAtIndex:"), idx1), t2);
    send(t2, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 1);
    send(arr, sel("removeObjectAtIndex:"), idx1);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 2); /* t2 released */
    TEST_ASSERT_INT_EQ(qa_arr_count(arr), 1);
    TEST_ASSERT_PTR_EQ(send(arr, sel("objectAtIndex:"), idx0), null_object());
    send(idx0, sel("release"));
    send(idx1, sel("release"));
    send(arr, sel("release"));

    /* ---- Dictionary ---- */
    id d = send(Dictionary, sel("new"));
    TEST_ASSERT_INT_EQ(qa_dict_count(d), 0);
    TEST_ASSERT_PTR_EQ(send(d, sel("objectForKey:"), nil), nil);
    TEST_ASSERT_PTR_EQ(send(d, sel("removeObjectForKey:"), nil), nil);

    id kn = string_from_cstr("nullKey");
    qa_set(d, null_object(), kn);
    TEST_ASSERT_PTR_EQ(send(d, sel("objectForKey:"), kn), null_object());
    TEST_ASSERT_INT_EQ(qa_dict_count(d), 1);

    /* Key copy isolation: mutate the caller's key after insertion. */
    id kname = string_from_cstr("name");
    id v41 = box_int(41);
    qa_set(d, v41, kname);
    send(v41, sel("release"));
    id bang = string_from_cstr("!");
    send(kname, sel("appendString:"), bang);
    send(bang, sel("release"));
    id probeName = string_from_cstr("name");
    id probeNameBang = string_from_cstr("name!");
    id gotName = send(d, sel("objectForKey:"), probeName);
    TEST_ASSERT(gotName != nil);
    TEST_ASSERT_INT_EQ(unbox_int(gotName), 41);
    TEST_ASSERT_PTR_EQ(send(d, sel("objectForKey:"), probeNameBang), nil);
    TEST_ASSERT_INT_EQ(qa_dict_count(d), 2);

    /* Same value object written twice to the same key, then overwritten.
       Drop the caller's +1 before the repeated write so the dictionary is
       the sole owner; a release-old-before-retain-new bug would deallocate it. */
    id ksame = string_from_cstr("same");
    id tsame = send(tracked, sel("new"));
    qa_set(d, tsame, ksame);
    send(tsame, sel("release")); /* dictionary is now sole owner */
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 2);
    TEST_ASSERT(unbox_ullong(send(tsame, sel("retainCount"))) == 1);
    qa_set(d, tsame, ksame);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 2); /* still alive; repeated write is safe */
    TEST_ASSERT_PTR_EQ(send(d, sel("objectForKey:"), ksame), tsame);
    TEST_ASSERT(unbox_ullong(send(tsame, sel("retainCount"))) == 1);
    id tsame2 = send(tracked, sel("new"));
    qa_set(d, tsame2, ksame);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 3); /* old value released */
    TEST_ASSERT_PTR_EQ(send(d, sel("objectForKey:"), ksame), tsame2);
    send(tsame2, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 3);
    TEST_ASSERT_INT_EQ(qa_dict_count(d), 3);

    id probeSame = string_from_cstr("same");
    send(d, sel("removeObjectForKey:"), probeSame);
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 4); /* tsame2 released on removal */
    TEST_ASSERT_INT_EQ(qa_dict_count(d), 2);

    /* Cross-type Number keys rely on equal numbers sharing a hash. */
    id k1 = box_int(1);
    id v100 = box_int(100);
    qa_set(d, v100, k1);
    id probeD1 = box_double(1.0);
    id got100 = send(d, sel("objectForKey:"), probeD1);
    TEST_ASSERT(got100 != nil);
    TEST_ASSERT_INT_EQ(unbox_int(got100), 100);
    TEST_ASSERT_INT_EQ(qa_dict_count(d), 3);
    id k0 = box_int(0);
    id v7 = box_int(7);
    qa_set(d, v7, k0);
    id probeNeg0 = box_double(-0.0);
    id got7 = send(d, sel("objectForKey:"), probeNeg0);
    TEST_ASSERT(got7 != nil);
    TEST_ASSERT_INT_EQ(unbox_int(got7), 7);
    TEST_ASSERT_INT_EQ(qa_dict_count(d), 4);

    id keys = send(d, sel("allKeys")); /* autoreleased Array */
    TEST_ASSERT_INT_EQ(qa_arr_count(keys), 4);
    TEST_ASSERT(qa_bool(keys, sel("containsObject:"), probeName));
    TEST_ASSERT(qa_bool(keys, sel("containsObject:"), kn));
    TEST_ASSERT(qa_bool(keys, sel("containsObject:"), probeD1));
    TEST_ASSERT(qa_bool(keys, sel("containsObject:"), probeNeg0));
    TEST_ASSERT(!qa_bool(keys, sel("containsObject:"), probeSame));

    id dcp = send(d, sel("copy"));
    TEST_ASSERT(dcp != d);
    TEST_ASSERT(qa_bool(d, sel("isEqual:"), dcp));
    TEST_ASSERT(qa_num_hash(d) == qa_num_hash(dcp));
    TEST_ASSERT_PTR_EQ(send(dcp, sel("objectForKey:"), kn), null_object());
    TEST_ASSERT_INT_EQ(qa_dict_count(dcp), 4);
    send(dcp, sel("release"));

    send(d, sel("release"));
    send(kn, sel("release"));
    send(kname, sel("release"));
    send(probeName, sel("release"));
    send(probeNameBang, sel("release"));
    send(ksame, sel("release"));
    send(probeSame, sel("release"));
    send(k1, sel("release"));
    send(v100, sel("release"));
    send(probeD1, sel("release"));
    send(k0, sel("release"));
    send(v7, sel("release"));
    send(probeNeg0, sel("release"));
    send(pool, sel("drain"));
}

/* ------------------------------------------------------------------ */
/* 8. Ownership flag inference/overrides, replace semantics            */
/* ------------------------------------------------------------------ */

static id qa_ret_self(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    return self;
}

static id qa_ret_object(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return Object;
}

static id qa_ret_string(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)args;
    (void)argc;
    return String;
}

static id qa_choose_second(id self, Method cmd, const id *args, size_t argc) {
    (void)self;
    (void)cmd;
    (void)argc;
    return args[1];
}

typedef struct {
    const char *name;
    int add_flag;
    int expected;
} QaOwnCase;

static void qa_ownership_flags_and_replace(void) {
    oop_runtime_init();
    Class flags = class_create("TQAFlags", Object);
    static const QaOwnCase cases[] = {
        {"alloc", OOP_OWNERSHIP_AUTO, 1},
        {"new", OOP_OWNERSHIP_AUTO, 1},
        {"copy", OOP_OWNERSHIP_AUTO, 1},
        {"mutableCopy", OOP_OWNERSHIP_AUTO, 1},
        {"copyThing:", OOP_OWNERSHIP_AUTO, 0},
        {"newValue:", OOP_OWNERSHIP_AUTO, 0},
        {"allocate:", OOP_OWNERSHIP_AUTO, 0},
        {"mutableCopyWithZone:", OOP_OWNERSHIP_AUTO, 0},
        {"copyExplicitNo", OOP_RETURNS_NOT_OWNED, 0},
        {"newExplicitNo:", OOP_RETURNS_NOT_OWNED, 0},
        {"mutableCopyExplicitNo", OOP_RETURNS_NOT_OWNED, 0},
        {"customOwned", OOP_RETURNS_OWNED, 1},
        {"customOwned:", OOP_RETURNS_OWNED, 1},
        {"plainNotOwned", OOP_RETURNS_NOT_OWNED, 0},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        SEL s = sel(cases[i].name);
        class_addClassMethod(flags, s, qa_choose_second, cases[i].add_flag);
        Method m = class_getMethod(object_getClass(flags), s);
        TEST_ASSERT(m != nil);
        TEST_ASSERT_INT_EQ(method_returnsOwned(m), cases[i].expected);
        TEST_ASSERT_PTR_EQ(method_getOwner(m), class_getMetaclass(flags));
        TEST_ASSERT_PTR_EQ(method_getName(m), s);
        TEST_ASSERT(method_getImplementation(m) == qa_choose_second);
    }
    Class fsub = class_create("TQAFlagSub", flags);
    Method inherited = class_getMethod(object_getClass(fsub), sel("customOwned:"));
    TEST_ASSERT_PTR_EQ(inherited, class_getMethod(object_getClass(flags), sel("customOwned:")));
    TEST_ASSERT_PTR_EQ(method_getOwner(inherited), class_getMetaclass(flags));
    TEST_ASSERT_INT_EQ(method_returnsOwned(inherited), 1);

    /* Property accessors are always explicit +0, even when the getter name is in the +1 family. */
    Class pcls = class_create("TQAPropFlags", Object);
    Property pc = class_addProperty(pcls, "copy", OOP_PROP_STRONG);
    Property pn = class_addProperty(pcls, "new", OOP_PROP_STRONG);
    TEST_ASSERT_PTR_EQ(method_getName(property_getGetter(pc)), sel("copy"));
    TEST_ASSERT_PTR_EQ(method_getName(property_getSetter(pc)), sel("setCopy:"));
    TEST_ASSERT_PTR_EQ(method_getName(property_getGetter(pn)), sel("new"));
    TEST_ASSERT_PTR_EQ(method_getName(property_getSetter(pn)), sel("setNew:"));
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getGetter(pc)), 0);
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getSetter(pc)), 0);
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getGetter(pn)), 0);
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getSetter(pn)), 0);

    /* class_replaceMethod on an inherited selector adds to the subclass own table. */
    Class ob = class_create("TQAFlagOwnerBase", Object);
    Class os = class_create("TQAFlagOwnerSub", ob);
    class_addMethod(ob, sel("tag"), qa_ret_self, OOP_OWNERSHIP_AUTO);
    Method inheritedTag = class_getMethod(os, sel("tag"));
    TEST_ASSERT_PTR_EQ(method_getOwner(inheritedTag), ob);
    TEST_ASSERT_INT_EQ(method_returnsOwned(inheritedTag), 0);
    class_replaceMethod(os, sel("tag"), qa_ret_object, OOP_RETURNS_OWNED);
    Method own = class_getMethod(os, sel("tag"));
    TEST_ASSERT(own != inheritedTag);
    TEST_ASSERT_PTR_EQ(method_getOwner(own), os);
    TEST_ASSERT_INT_EQ(method_returnsOwned(own), 1);
    TEST_ASSERT(method_getImplementation(own) == qa_ret_object);
    TEST_ASSERT(method_getImplementation(class_getMethod(ob, sel("tag"))) == qa_ret_self);

    id bo = send(ob, sel("new"));
    id so = send(os, sel("new"));
    TEST_ASSERT_PTR_EQ(send(bo, sel("tag")), bo);
    TEST_ASSERT_PTR_EQ(send(so, sel("tag")), Object);
    send(bo, sel("release"));

    /* Replacing an own method swaps the table entry; the old Method stays immortal. */
    class_replaceMethod(os, sel("tag"), qa_ret_string, OOP_RETURNS_NOT_OWNED);
    Method now = class_getMethod(os, sel("tag"));
    TEST_ASSERT(now != own);
    TEST_ASSERT_PTR_EQ(method_getOwner(now), os);
    TEST_ASSERT_INT_EQ(method_returnsOwned(now), 0);
    TEST_ASSERT(method_getImplementation(now) == qa_ret_string);
    TEST_ASSERT_INT_EQ(method_returnsOwned(own), 1);
    TEST_ASSERT(method_getImplementation(own) == qa_ret_object);
    TEST_ASSERT_PTR_EQ(send(so, sel("tag")), String);
    send(so, sel("release"));

    Method objCopy = class_getMethod(os, sel("copy"));
    TEST_ASSERT_PTR_EQ(method_getOwner(objCopy), Object);
    TEST_ASSERT_INT_EQ(method_returnsOwned(objCopy), 1);
}

/* ------------------------------------------------------------------ */
/* 9. Property auto-finalize on alloc, layout, size query finalize     */
/* ------------------------------------------------------------------ */

static void qa_property_auto_finalize_layout(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    g_qa_deallocs = 0;
    Class tracked = qa_tracked_class("TQAPropTracked");

    Class base = class_create("TQAAutoBase", Object);
    Property pBaseVal = class_addProperty(base, "baseVal", OOP_PROP_STRONG);
    Property pBaseName = class_addProperty(base, "baseName", OOP_PROP_COPY);
    TEST_ASSERT(!class_isFinalized(base));
    id h = send(base, sel("new")); /* first alloc auto-finalizes */
    TEST_ASSERT(class_isFinalized(base));
    TEST_ASSERT(property_getOffset(pBaseName) == property_getOffset(pBaseVal) + sizeof(id));
    TEST_ASSERT(class_getInstanceSize(base) == property_getOffset(pBaseName) + sizeof(id));

    Class child = class_create("TQAChildAuto", base);
    Property pChildVal = class_addProperty(child, "childVal", OOP_PROP_STRONG);
    TEST_ASSERT(!class_isFinalized(child));
    TEST_ASSERT_PTR_EQ(class_getProperty(child, "baseVal"), pBaseVal);
    TEST_ASSERT_PTR_EQ(class_getProperty(child, "childVal"), pChildVal);
    TEST_ASSERT_PTR_EQ(class_getProperty(child, "missing"), nil);
    class_finalize(child);
    TEST_ASSERT(class_isFinalized(child));
    TEST_ASSERT(property_getOffset(pChildVal) == class_getInstanceSize(base));
    TEST_ASSERT(class_getInstanceSize(child) == property_getOffset(pChildVal) + sizeof(id));

    id ch = send(child, sel("new"));
    id tv = send(tracked, sel("new"));
    send(ch, sel("setBaseVal:"), tv);
    send(tv, sel("release"));
    id cv = box_int(5);
    send(ch, sel("setChildVal:"), cv);
    send(cv, sel("release"));
    id nm = string_from_cstr("snap");
    send(ch, sel("setBaseName:"), nm);
    id bang = string_from_cstr("!");
    send(nm, sel("appendString:"), bang);
    send(bang, sel("release"));
    id gotName = send(ch, sel("baseName"));
    TEST_ASSERT(gotName != nm);
    TEST_ASSERT(strcmp(string_cstr(gotName), "snap") == 0);
    TEST_ASSERT_PTR_EQ(send(ch, sel("baseVal")), tv);
    TEST_ASSERT_INT_EQ(unbox_int(send(ch, sel("childVal"))), 5);
    send(nm, sel("release"));
    send(h, sel("release"));
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 0);
    send(ch, sel("release")); /* inherited strong/copy fields cleaned via Object dealloc */
    TEST_ASSERT_INT_EQ(g_qa_deallocs, 1);

    /* class_getInstanceSize on an unfinalized class finalizes it as a side effect. */
    Class sz = class_create("TQASizeTrig", Object);
    Property psz = class_addProperty(sz, "p", OOP_PROP_STRONG);
    TEST_ASSERT(!class_isFinalized(sz));
    size_t szBytes = class_getInstanceSize(sz);
    TEST_ASSERT(class_isFinalized(sz));
    TEST_ASSERT(szBytes == property_getOffset(psz) + sizeof(id));
    TEST_ASSERT(szBytes > class_getInstanceSize(Object));

    send(pool, sel("drain"));
}

/* ------------------------------------------------------------------ */
/* Abort-path tests (run in child processes by the harness)            */
/* ------------------------------------------------------------------ */

/* Auto-finalize via alloc, then adding another property must abort. */
static void qa_abort_property_after_auto_finalize(void) {
    oop_runtime_init();
    Class c = class_create("TQAAbortAuto", Object);
    (void)class_addProperty(c, "x", OOP_PROP_STRONG);
    id o = send(c, sel("new"));
    send(o, sel("release"));
    (void)class_addProperty(c, "y", OOP_PROP_STRONG);
}

/* property_getOffset is only legal after the owning class is finalized. */
static void qa_abort_property_offset_before_finalize(void) {
    oop_runtime_init();
    Class c = class_create("TQAAbortOffset", Object);
    Property p = class_addProperty(c, "x", OOP_PROP_STRONG);
    (void)property_getOffset(p);
}

/* INTERNAL classes (Property) cannot be allocated directly. */
static void qa_abort_internal_property_alloc(void) {
    oop_runtime_init();
    (void)send(PropertyClass, sel("alloc"));
}

/* Autoreleasing without any active pool must abort. */
static void qa_abort_autorelease_without_pool(void) {
    oop_runtime_init();
    Class c = class_create("TQAAbortNoPool", Object);
    id o = send(c, sel("new"));
    (void)send(o, sel("autorelease"));
}

/* Metaclasses cannot be allocated directly. */
static void qa_abort_metaclass_alloc(void) {
    oop_runtime_init();
    Class c = class_create("TQAAbortMeta", Object);
    (void)send(class_getMetaclass(c), sel("alloc"));
}

void oop_register_qa_tests(void) {
    oop_test_add("qa_class_super_chain_and_dispatch", qa_class_super_chain_and_dispatch, 0);
    oop_test_add("qa_runtime_properties_strong_weak_copy", qa_runtime_properties_strong_weak_copy,
                 0);
    oop_test_add("qa_mrc_nested_pools_and_immortal", qa_mrc_nested_pools_and_immortal, 0);
    oop_test_add("qa_send_nil_and_wide_arity", qa_send_nil_and_wide_arity, 0);
    oop_test_add("qa_number_cross_type_equality", qa_number_cross_type_equality, 0);
    oop_test_add("qa_string_bytes_self_append_copy", qa_string_bytes_self_append_copy, 0);
    oop_test_add("qa_containers_null_and_dict_keys", qa_containers_null_and_dict_keys, 0);
    oop_test_add("qa_ownership_flags_and_replace", qa_ownership_flags_and_replace, 0);
    oop_test_add("qa_property_auto_finalize_layout", qa_property_auto_finalize_layout, 0);
    oop_test_add("qa_abort_property_after_auto_finalize", qa_abort_property_after_auto_finalize, 1);
    oop_test_add("qa_abort_property_offset_before_finalize",
                 qa_abort_property_offset_before_finalize, 1);
    oop_test_add("qa_abort_internal_property_alloc", qa_abort_internal_property_alloc, 1);
    oop_test_add("qa_abort_autorelease_without_pool", qa_abort_autorelease_without_pool, 1);
    oop_test_add("qa_abort_metaclass_alloc", qa_abort_metaclass_alloc, 1);
}
