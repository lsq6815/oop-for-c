#include "oop_internal.h"
#include <float.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(double) == sizeof(uint64_t),
               "number_hash_bits requires a 64-bit double");

static int eq_sd(long long s, double d) {
    if (!(d >= -DBL_MAX && d <= DBL_MAX)) return 0;
    if (d < -9223372036854775808.0 || d >= 9223372036854775808.0) return 0;
    long long ll = (long long)d;
    if ((double)ll != d) return 0;
    return s == ll;
}

static int eq_ud(unsigned long long u, double d) {
    if (!(d >= 0.0 && d < 18446744073709551616.0)) return 0;
    if (d < 9223372036854775808.0) {
        long long ll = (long long)d;
        if ((double)ll != d) return 0;
        return u == (unsigned long long)ll;
    } else {
        unsigned long long ull = (unsigned long long)d;
        if ((double)ull != d) return 0;
        return u == ull;
    }
}

static int number_equal(const struct oop_number *a, const struct oop_number *b) {
    switch (a->kind) {
    case OOP_NUMBER_SIGNED:
        if (b->kind == OOP_NUMBER_SIGNED) return a->value.s == b->value.s;
        if (b->kind == OOP_NUMBER_UNSIGNED) {
            return a->value.s >= 0 &&
                   (unsigned long long)a->value.s == b->value.u;
        }
        return eq_sd(a->value.s, b->value.d);
    case OOP_NUMBER_UNSIGNED:
        if (b->kind == OOP_NUMBER_UNSIGNED) return a->value.u == b->value.u;
        if (b->kind == OOP_NUMBER_SIGNED) {
            return b->value.s >= 0 &&
                   a->value.u == (unsigned long long)b->value.s;
        }
        return eq_ud(a->value.u, b->value.d);
    case OOP_NUMBER_DOUBLE:
        if (b->kind == OOP_NUMBER_DOUBLE) return a->value.d == b->value.d;
        if (b->kind == OOP_NUMBER_SIGNED) return eq_sd(b->value.s, a->value.d);
        return eq_ud(b->value.u, a->value.d);
    default:
        return 0;
    }
}

static uint64_t number_hash_bits(const struct oop_number *n) {
    switch (n->kind) {
    case OOP_NUMBER_SIGNED:
        return oop_hash_u64((uint64_t)n->value.s);
    case OOP_NUMBER_UNSIGNED:
        return oop_hash_u64((uint64_t)n->value.u);
    case OOP_NUMBER_DOUBLE: {
        double d = n->value.d;
        if (d == 0.0) return oop_hash_u64(0);
        if (d >= -9223372036854775808.0 && d < 9223372036854775808.0) {
            long long ll = (long long)d;
            if ((double)ll == d) return oop_hash_u64((uint64_t)ll);
        } else if (d >= 9223372036854775808.0 && d < 18446744073709551616.0) {
            unsigned long long ull = (unsigned long long)d;
            if ((double)ull == d) return oop_hash_u64((uint64_t)ull);
        }
        uint64_t bits;
        memcpy(&bits, &d, sizeof(bits));
        return oop_hash_u64(bits);
    }
    default:
        return 0;
    }
}

static id number_is_equal(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)argc;
    id other = args[0];
    if (other == nil || !oop_is_kind_of(other, Number)) {
        return oop_autorelease_return(box_bool(false));
    }
    return oop_autorelease_return(
        box_bool(number_equal((const struct oop_number *)self,
                              (const struct oop_number *)other) != 0));
}

static id number_hash(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    return oop_autorelease_return(
        box_ullong(number_hash_bits((const struct oop_number *)self)));
}

static id number_copy(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    oop_retain_raw(self);
    return self;
}

static id number_description(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    const struct oop_number *n = (const struct oop_number *)self;
    char buf[64];
    switch (n->kind) {
    case OOP_NUMBER_SIGNED:
        snprintf(buf, sizeof buf, "%lld", n->value.s);
        break;
    case OOP_NUMBER_UNSIGNED:
        snprintf(buf, sizeof buf, "%llu", n->value.u);
        break;
    case OOP_NUMBER_DOUBLE:
        snprintf(buf, sizeof buf, "%.17g", n->value.d);
        break;
    default:
        oop_fatal("number description: invalid kind");
    }
    return oop_autorelease_return(string_from_cstr(buf));
}

void oop_number_install(void) {
    ((struct oop_class *)Number)->instance_size = sizeof(struct oop_number);
    class_addMethod(Number, sel("isEqual:"), number_is_equal, OOP_OWNERSHIP_AUTO);
    class_addMethod(Number, sel("hash"), number_hash, OOP_OWNERSHIP_AUTO);
    class_addMethod(Number, sel("copy"), number_copy, OOP_OWNERSHIP_AUTO);
    class_addMethod(Number, sel("description"), number_description, OOP_OWNERSHIP_AUTO);
    oop_finalize_builtin(Number);
}
