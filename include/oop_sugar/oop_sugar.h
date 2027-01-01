#ifndef OOP_SUGAR_OOP_SUGAR_H
#define OOP_SUGAR_OOP_SUGAR_H

#include <oop/oop.h>
#include <stdbool.h>
#include <stddef.h>

/**
 * @defgroup sugar Optional Syntax Sugar
 * @brief Standalone macro sugar over `send` and existing C entry points
 * (`<oop_sugar/oop_sugar.h>`).
 *
 * This header is optional and is never included by `<oop/oop.h>`. Including it defines lowercase
 * general message macros and uppercase built-in class macros; core runtime behavior, method lookup,
 * and MRC ownership rules are unchanged. All wrappers only call public `<oop/oop.h>` entry points.
 *
 * Unless stated otherwise for `nil` receivers, macros behave like the underlying selectors and
 * require an active `AutoreleasePool` whenever the underlying method returns an autoreleased object
 * (including scalar helpers that internally unbox a temporary autoreleased `Number`).
 * See the manual page @ref api_sugar for the full selector mapping and pool lifetime rules.
 * @{
 */

/** @cond INTERNAL */
#ifndef DOXYGEN_SHOULD_SKIP_THIS

static inline bool oop_sugar_detail_bool_or_false(id r) {
    return r == nil ? false : unbox_bool(r);
}

static inline unsigned long long oop_sugar_detail_ullong_or_zero(id r) {
    return r == nil ? 0ULL : unbox_ullong(r);
}

static inline size_t oop_sugar_detail_size_or_zero(id r) {
    return r == nil ? (size_t)0 : (size_t)unbox_ullong(r);
}

static inline int oop_sugar_detail_int_or_zero(id r) {
    return r == nil ? 0 : unbox_int(r);
}

#endif
/** @endcond */

/**
 * @brief Retain an object (`-retain`).
 * @param obj Receiver (`id` or `nil`).
 * @return `obj` itself (`id`, +0; refcount incremented by 1 when `obj` is non-`nil` and mortal).
 * @note Pools abort on `-retain` per the underlying implementation; `nil` returns `nil`.
 */
#define retain(obj) send((obj), sel("retain"))

/**
 * @brief Release one +1 reference of an object (`-release`).
 * @param obj Receiver (`id` or `nil`).
 * @note Expands to a `void` statement; pools abort on `-release` per underlying behavior.
 */
#define release(obj) ((void)send((obj), sel("release")))

/**
 * @brief Autorelease an object into the active pool (`-autorelease`).
 * @param obj Receiver (`id` or `nil`).
 * @return `obj` itself (`id`, +0; autorelease semantics). Aborts via underlying `-autorelease` if a
 * non-immortal non-`nil` object is autoreleased with no active pool.
 */
#define autorelease(obj) send((obj), sel("autorelease"))

/**
 * @brief Return an object's current strong retain count (`-retainCount`).
 * @param obj Receiver (`id` or `nil`).
 * @return `unsigned long long` retain count (`0` when `obj` is `nil`, `ULLONG_MAX` for immortals).
 * @warning Aborts via underlying `oop_fatal` on non-`nil` `obj` without an active pool, or on a
 * receiver whose `retainCount` IMP fails.
 */
#define retain_count(obj) oop_sugar_detail_ullong_or_zero(send((obj), sel("retainCount")))

/**
 * @brief Copy an object (`-copy`).
 * @param obj Receiver (`id` or `nil`).
 * @return New or retained `id` (**+1**, caller owns and must `release` or `autorelease`), or `nil`.
 * @warning Aborts via `oop_fatal` on non-`nil` classes that do not support `-copy`.
 */
#define copy(obj) send((obj), sel("copy"))

/**
 * @brief Return an object's description string (`-description`).
 * @param obj Receiver (`id` or `nil`).
 * @return `String` handle as `id` (+0, usually autoreleased; `nil` when `obj` is `nil`).
 * @warning Aborts via `oop_fatal` if the receiver's `-description` fails (e.g. no active pool).
 */
#define description(obj) send((obj), sel("description"))

/**
 * @brief Return an object's hash value (`-hash`).
 * @param obj Receiver (`id` or `nil`).
 * @return `unsigned long long` hash (`0` when `obj` is `nil`).
 * @warning Aborts via `oop_fatal` on non-`nil` `obj` without an active pool, or if `-hash` fails.
 */
#define hash(obj) oop_sugar_detail_ullong_or_zero(send((obj), sel("hash")))

/**
 * @brief Compare two objects with `-isEqual:` (`bool` result).
 * @param lhs Left-hand object (`id` or `nil` receiver).
 * @param rhs Right-hand object (`id` or `nil` argument).
 * @return `true` or `false` (`false` when `lhs` is `nil` or comparison result is `nil`).
 * @warning Aborts via `oop_fatal` on non-`nil` `lhs` without an active pool, or if `-isEqual:`
 * returns a non-`Number` non-`nil` object.
 */
#define equal(lhs, rhs) oop_sugar_detail_bool_or_false(send((lhs), sel("isEqual:"), (rhs)))

/**
 * @brief Test whether an object's class chain includes a class (`-isKindOf:`).
 * @param obj Receiver (`id` or `nil`).
 * @param cls Class handle (`Class` / `id`, or `nil` which yields `false`).
 * @return `true` or `false` (`false` when `obj` is `nil`).
 * @warning Aborts via `oop_fatal` on non-`nil` `obj` without an active pool or on invalid `cls`.
 */
#define is_kind_of(obj, cls) oop_sugar_detail_bool_or_false(send((obj), sel("isKindOf:"), (cls)))

/**
 * @brief Test whether an object's exact class equals a class (`-isMemberOf:`).
 * @param obj Receiver (`id` or `nil`).
 * @param cls Class handle (`Class` / `id`, or `nil` which yields `false`).
 * @return `true` or `false` (`false` when `obj` is `nil`).
 * @warning Aborts via `oop_fatal` on non-`nil` `obj` without an active pool or on invalid `cls`.
 */
#define is_member_of(obj, cls)                                                                     \
    oop_sugar_detail_bool_or_false(send((obj), sel("isMemberOf:"), (cls)))

/**
 * @brief Test whether an object responds to a selector (`-respondsToSelector:`).
 * @param obj Receiver (`id` or `nil`).
 * @param sel_obj Selector handle (`SEL` / `id`); must be a Selector when `obj` is non-`nil`.
 * @return `true` or `false` (`false` when `obj` is `nil`).
 * @warning Aborts via `oop_fatal` if `obj` is non-`nil` and `sel_obj` is `nil`/non-Selector, or
 * when there is no active pool on a non-`nil` receiver.
 */
#define responds_to(obj, sel_obj)                                                                  \
    oop_sugar_detail_bool_or_false(send((obj), sel("respondsToSelector:"), (sel_obj)))

/**
 * @brief Return the immortal `Null` singleton (`+null` sent to `Null`).
 * @return The `Null` singleton object (`id`, +0, immortal); safe to place in containers.
 */
#define null() send(Null, sel("null"))

/** @} */

#endif
