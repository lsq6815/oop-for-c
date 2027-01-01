#ifndef OOP_OOP_VALUE_H
#define OOP_OOP_VALUE_H

#include "oop_types.h"
#include <stdbool.h>

/**
 * @defgroup boxing Boxing and Unboxing Primitives
 * @brief Convert primitive C values to and from `Number` and `Pointer` objects.
 *
 * All `box_*` functions return a newly allocated **+1** object (caller must `release` or
 * `autorelease`). All `unbox_*` functions abort via `oop_fatal` if passed `nil` or an object that
 * is not an instance of the expected class (`Number` or `Pointer`).
 * @{
 */

/** @brief Box a boolean as a signed `Number` (0 or 1). @return New `Number` (+1). */
id box_bool(bool v);
/** @brief Box a `short` value. @return New `Number` (+1). */
id box_short(short v);
/** @brief Box an `unsigned short` value. @return New `Number` (+1). */
id box_ushort(unsigned short v);
/** @brief Box an `int` value. @return New `Number` (+1). */
id box_int(int v);
/** @brief Box an `unsigned int` value. @return New `Number` (+1). */
id box_uint(unsigned int v);
/** @brief Box a `long` value (stored in the signed 64-bit slot). @return New `Number` (+1). */
id box_long(long v);
/** @brief Box an `unsigned long` value. @return New `Number` (+1). */
id box_ulong(unsigned long v);
/** @brief Box a `long long` value. @return New `Number` (+1). */
id box_llong(long long v);
/** @brief Box an `unsigned long long` value. @return New `Number` (+1). */
id box_ullong(unsigned long long v);
/** @brief Box a `float` value (stored as `double`). @return New `Number` (+1). */
id box_float(float v);
/** @brief Box a `double` value. @return New `Number` (+1). */
id box_double(double v);

/**
 * @brief Unbox a Number as `bool` (false only when the stored value is 0 or 0.0; NaN is true).
 * @param n Non-`nil` Number object.
 * @return Boolean truth value.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
bool unbox_bool(id n);

/**
 * @brief Unbox a Number as `short` using defined conversion rules.
 * @param n Non-`nil` Number object.
 * @return Converted `short`. Integer sources are truncated modulo 2^N (two's complement); double
 * sources truncate toward zero, map NaN to 0, and clamp to `[SHRT_MIN, SHRT_MAX]`.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
short unbox_short(id n);

/**
 * @brief Unbox a Number as `unsigned short` (integer modulo 2^N; double truncates, NaN -> 0,
 * clamped).
 * @param n Non-`nil` Number object. @return Converted `unsigned short`.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
unsigned short unbox_ushort(id n);

/**
 * @brief Unbox a Number as `int` (integer modulo 2^N; double truncates, NaN -> 0, clamped).
 * @param n Non-`nil` Number object. @return Converted `int`.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
int unbox_int(id n);

/**
 * @brief Unbox a Number as `unsigned int` (integer modulo 2^N; negative/NaN double -> 0, clamped).
 * @param n Non-`nil` Number object. @return Converted `unsigned int`.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
unsigned int unbox_uint(id n);

/**
 * @brief Unbox a Number as `long` (integer modulo 2^N; double truncates, NaN -> 0, clamped).
 * @param n Non-`nil` Number object. @return Converted `long`.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
long unbox_long(id n);

/**
 * @brief Unbox a Number as `unsigned long` (integer modulo 2^N; negative/NaN double -> 0, clamped).
 * @param n Non-`nil` Number object. @return Converted `unsigned long`.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
unsigned long unbox_ulong(id n);

/**
 * @brief Unbox a Number as `long long` (integer modulo 2^64; double truncates, NaN -> 0, clamped).
 * @param n Non-`nil` Number object. @return Converted `long long`.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
long long unbox_llong(id n);

/**
 * @brief Unbox a Number as `unsigned long long` (integer modulo 2^64; negative/NaN double -> 0,
 * clamped).
 * @param n Non-`nil` Number object. @return Converted `unsigned long long`.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
unsigned long long unbox_ullong(id n);

/**
 * @brief Unbox a Number as `float` (via `double` conversion; finite overflow clamps to
 * `+-FLT_MAX`).
 *
 * NaN and infinity are preserved (`NAN`, `INFINITY`, `-INFINITY`).
 * @param n Non-`nil` Number object. @return Converted `float`.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
float unbox_float(id n);

/**
 * @brief Unbox a Number as `double` using standard C numeric conversion.
 * @param n Non-`nil` Number object. @return Converted `double`.
 * @warning Aborts if `n` is `nil` or not a `Number`.
 */
double unbox_double(id n);

/**
 * @brief Box a raw C pointer into a new `Pointer` object.
 * @param p Any `void *` pointer; `NULL` is allowed and boxes to a non-`nil` Pointer (`0x0`).
 * @return Newly allocated `Pointer` object (+1, caller owns).
 */
id box_ptr(void *p);

/**
 * @brief Extract the raw `void *` pointer from a `Pointer` object.
 * @param p Non-`nil` Pointer object.
 * @return Stored raw pointer (may be `NULL`).
 * @warning Aborts if `p` is `nil` or not a `Pointer` instance.
 */
void *unbox_ptr(id p);

/** @} */

/**
 * @defgroup value_entry String and Null Entry Points
 * @brief Non-selector C entry points for String construction/inspection and the Null singleton.
 * @{
 */

/**
 * @brief Create a new mutable String from a NUL-terminated C string.
 * @param s Non-NULL NUL-terminated byte string (copied up to `strlen(s)`, UTF-8 passed through).
 * @return Newly allocated `String` (+1, caller must release or autorelease).
 * @warning Aborts if `s` is NULL.
 */
id string_from_cstr(const char *s);

/**
 * @brief Create a new mutable String from an explicit byte buffer (embedded NUL bytes allowed).
 * @param bytes Source byte buffer; may be NULL only when `len` is 0.
 * @param len Number of bytes to copy.
 * @return Newly allocated `String` (+1) with trailing internal `'\0'` stored after the `len` bytes.
 * @warning Aborts if `bytes` is NULL with `len > 0` or `len` overflows buffer size.
 */
id string_from_bytes(const char *bytes, size_t len);

/**
 * @brief Borrow a String's internal NUL-terminated byte buffer.
 *
 * Returned pointer remains valid only until the String is next mutated (`appendString:`) or
 * deallocated. Copy or `retain`/`autorelease` the String itself if it must outlive that window.
 *
 * @param s Non-`nil` String object.
 * @return Borrowed pointer to internal buffer (never NULL, `bytes[length] == '\0'`).
 * @warning Aborts if `s` is `nil` or not a `String` instance.
 */
const char *string_cstr(id s);

/**
 * @brief Return the global immortal `Null` singleton.
 *
 * Equivalent to `send(Null, sel("null"))`. Same semantics as `nil` for messaging is NOT intended:
 * this is a real object (`id`) usable inside `Array` and `Dictionary` to represent emptiness.
 *
 * @return The immortal `Null` singleton (+0; retain/release are no-ops).
 */
id null_object(void);

/** @} */

#endif
