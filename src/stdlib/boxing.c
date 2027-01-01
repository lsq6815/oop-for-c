#include "oop_internal.h"
#include <float.h>
#include <limits.h>
#include <math.h>

static id box_allocate_number(int kind) {
    oop_ensure_init();
    id obj = oop_alloc_raw(Number);
    ((struct oop_number *)obj)->kind = kind;
    return obj;
}

id box_bool(bool v) {
    id obj = box_allocate_number(OOP_NUMBER_SIGNED);
    ((struct oop_number *)obj)->value.s = v ? 1 : 0;
    return obj;
}

id box_short(short v) {
    id obj = box_allocate_number(OOP_NUMBER_SIGNED);
    ((struct oop_number *)obj)->value.s = v;
    return obj;
}

id box_ushort(unsigned short v) {
    id obj = box_allocate_number(OOP_NUMBER_UNSIGNED);
    ((struct oop_number *)obj)->value.u = v;
    return obj;
}

id box_int(int v) {
    id obj = box_allocate_number(OOP_NUMBER_SIGNED);
    ((struct oop_number *)obj)->value.s = v;
    return obj;
}

id box_uint(unsigned int v) {
    id obj = box_allocate_number(OOP_NUMBER_UNSIGNED);
    ((struct oop_number *)obj)->value.u = v;
    return obj;
}

id box_long(long v) {
    id obj = box_allocate_number(OOP_NUMBER_SIGNED);
    ((struct oop_number *)obj)->value.s = v;
    return obj;
}

id box_ulong(unsigned long v) {
    id obj = box_allocate_number(OOP_NUMBER_UNSIGNED);
    ((struct oop_number *)obj)->value.u = v;
    return obj;
}

id box_llong(long long v) {
    id obj = box_allocate_number(OOP_NUMBER_SIGNED);
    ((struct oop_number *)obj)->value.s = v;
    return obj;
}

id box_ullong(unsigned long long v) {
    id obj = box_allocate_number(OOP_NUMBER_UNSIGNED);
    ((struct oop_number *)obj)->value.u = v;
    return obj;
}

id box_float(float v) {
    id obj = box_allocate_number(OOP_NUMBER_DOUBLE);
    ((struct oop_number *)obj)->value.d = (double)v;
    return obj;
}

id box_double(double v) {
    id obj = box_allocate_number(OOP_NUMBER_DOUBLE);
    ((struct oop_number *)obj)->value.d = v;
    return obj;
}

static struct oop_number *expect_number(id n) {
    oop_ensure_init();
    if (!oop_is_kind_of(n, Number)) {
        oop_fatal("unbox: value is not a Number");
    }
    return (struct oop_number *)n;
}

static long long signed_from_bits(uint64_t bits, int width) {
    uint64_t v = bits;
    if (width < 64) {
        v &= (1ULL << width) - 1ULL;
        if (v & (1ULL << (width - 1))) {
            return (long long)v - (long long)(1ULL << width);
        }
        return (long long)v;
    }
    if (v <= (uint64_t)LLONG_MAX) return (long long)v;
    return -(long long)(~v) - 1;
}

static unsigned long long unsigned_from_bits(uint64_t bits, int width) {
    if (width < 64) return bits & ((1ULL << width) - 1ULL);
    return bits;
}

static long long to_signed(struct oop_number *n, long long tmin, long long tmax, int width) {
    switch (n->kind) {
    case OOP_NUMBER_SIGNED:
        return signed_from_bits((uint64_t)n->value.s, width);
    case OOP_NUMBER_UNSIGNED:
        return signed_from_bits((uint64_t)n->value.u, width);
    case OOP_NUMBER_DOUBLE: {
        double d = n->value.d;
        if (d != d) return 0;
        if (d < (double)tmin) return tmin;
        double hi = (double)tmax + 1.0;
        if (d >= hi) return tmax;
        return (long long)d;
    }
    default:
        return 0;
    }
}

static unsigned long long to_unsigned(struct oop_number *n, unsigned long long tmax, int width) {
    switch (n->kind) {
    case OOP_NUMBER_SIGNED:
        return unsigned_from_bits((uint64_t)n->value.s, width);
    case OOP_NUMBER_UNSIGNED:
        return unsigned_from_bits((uint64_t)n->value.u, width);
    case OOP_NUMBER_DOUBLE: {
        double d = n->value.d;
        if (d != d) return 0;
        if (d <= 0.0) return 0;
        double hi = (double)tmax + 1.0;
        if (d >= hi) return tmax;
        return (unsigned long long)d;
    }
    default:
        return 0;
    }
}

static double to_double(struct oop_number *n) {
    switch (n->kind) {
    case OOP_NUMBER_SIGNED:
        return (double)n->value.s;
    case OOP_NUMBER_UNSIGNED:
        return (double)n->value.u;
    case OOP_NUMBER_DOUBLE:
        return n->value.d;
    default:
        return 0.0;
    }
}

bool unbox_bool(id n) {
    struct oop_number *num = expect_number(n);
    switch (num->kind) {
    case OOP_NUMBER_SIGNED:
        return num->value.s != 0;
    case OOP_NUMBER_UNSIGNED:
        return num->value.u != 0;
    case OOP_NUMBER_DOUBLE:
        return num->value.d != 0.0;
    default:
        return false;
    }
}

short unbox_short(id n) {
    return (short)to_signed(expect_number(n), SHRT_MIN, SHRT_MAX, (int)(sizeof(short) * 8));
}

unsigned short unbox_ushort(id n) {
    return (unsigned short)to_unsigned(expect_number(n), USHRT_MAX,
                                       (int)(sizeof(unsigned short) * 8));
}

int unbox_int(id n) {
    return (int)to_signed(expect_number(n), INT_MIN, INT_MAX, (int)(sizeof(int) * 8));
}

unsigned int unbox_uint(id n) {
    return (unsigned int)to_unsigned(expect_number(n), UINT_MAX, (int)(sizeof(unsigned int) * 8));
}

long unbox_long(id n) {
    return (long)to_signed(expect_number(n), LONG_MIN, LONG_MAX, (int)(sizeof(long) * 8));
}

unsigned long unbox_ulong(id n) {
    return (unsigned long)to_unsigned(expect_number(n), ULONG_MAX,
                                      (int)(sizeof(unsigned long) * 8));
}

long long unbox_llong(id n) {
    return to_signed(expect_number(n), LLONG_MIN, LLONG_MAX, 64);
}

unsigned long long unbox_ullong(id n) {
    return to_unsigned(expect_number(n), ULLONG_MAX, 64);
}

float unbox_float(id n) {
    double d = to_double(expect_number(n));
    if (isnan(d)) return (float)NAN;
    if (isinf(d)) return d > 0.0 ? (float)INFINITY : -(float)INFINITY;
    if (d > (double)FLT_MAX) return FLT_MAX;
    if (d < -(double)FLT_MAX) return -FLT_MAX;
    return (float)d;
}

double unbox_double(id n) {
    return to_double(expect_number(n));
}

id box_ptr(void *p) {
    oop_ensure_init();
    id obj = oop_alloc_raw(Pointer);
    ((struct oop_pointer *)obj)->value = p;
    return obj;
}

void *unbox_ptr(id p) {
    oop_ensure_init();
    if (!oop_is_kind_of(p, Pointer)) {
        oop_fatal("unbox_ptr: value is not a Pointer");
    }
    return ((struct oop_pointer *)p)->value;
}

size_t oop_number_to_index(id n) {
    oop_ensure_init();
    if (!oop_is_kind_of(n, Number)) {
        oop_fatal("expected a Number index");
    }
    struct oop_number *num = (struct oop_number *)n;
    unsigned long long value;
    switch (num->kind) {
    case OOP_NUMBER_SIGNED:
        if (num->value.s < 0) oop_fatal("negative index");
        value = (unsigned long long)num->value.s;
        break;
    case OOP_NUMBER_UNSIGNED:
        value = num->value.u;
        break;
    case OOP_NUMBER_DOUBLE: {
        double d = num->value.d;
        if (!(d >= 0.0 && d < 18446744073709551616.0)) oop_fatal("invalid index");
        unsigned long long ull;
        if (d < 9223372036854775808.0) {
            ull = (unsigned long long)(long long)d;
        } else {
            ull = (unsigned long long)d;
        }
        if ((double)ull != d) oop_fatal("index is not an integer");
        value = ull;
        break;
    }
    default:
        oop_fatal("invalid index");
    }
    if (value > (unsigned long long)SIZE_MAX) oop_fatal("index out of range");
    return (size_t)value;
}
