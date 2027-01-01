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

static inline id oop_sugar_detail_object_at_index(id arr, size_t index) {
    id index_number = box_ullong((unsigned long long)index);
    id result = send(arr, sel("objectAtIndex:"), index_number);
    send(index_number, sel("release"));
    return result;
}

static inline void oop_sugar_detail_replace_object_at_index(id arr, size_t index, id obj) {
    id index_number = box_ullong((unsigned long long)index);
    (void)send(arr, sel("replaceObjectAtIndex:withObject:"), index_number, obj);
    send(index_number, sel("release"));
}

static inline void oop_sugar_detail_remove_object_at_index(id arr, size_t index) {
    id index_number = box_ullong((unsigned long long)index);
    (void)send(arr, sel("removeObjectAtIndex:"), index_number);
    send(index_number, sel("release"));
}

static inline int oop_sugar_detail_string_byte_at(id str, size_t index) {
    id index_number = box_ullong((unsigned long long)index);
    id result = send(str, sel("byteAt:"), index_number);
    send(index_number, sel("release"));
    return oop_sugar_detail_int_or_zero(result);
}

static inline id oop_sugar_detail_pool_new(void) {
    return send(send(AutoreleasePool, sel("alloc")), sel("init"));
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

/**
 * @brief Allocate an uninitialized instance of class `cls` (`+alloc`).
 * @param cls Class handle (`Class` / `id`, or `nil` which returns `nil`).
 * @return New instance (`id`, **+1**, caller owns); pair with `OBJECT_INIT` or release after use.
 * @warning Aborts via `oop_fatal` for metaclass, abstract `Value`, or INTERNAL classes.
 */
#define OBJECT_ALLOC(cls) send((cls), sel("alloc"))

/**
 * @brief Allocate and initialize an instance of class `cls` (`+new`).
 * @param cls Class handle (`Class` / `id`, or `nil` which returns `nil`).
 * @return Initialized instance (`id`, **+1**, caller owns).
 * @warning Aborts via `oop_fatal` for metaclass, abstract `Value`, or INTERNAL classes.
 */
#define OBJECT_NEW(cls) send((cls), sel("new"))

/**
 * @brief Send `-init` to an allocated instance.
 * @param obj Allocated instance (`id` or `nil`).
 * @return Initialized object (`id`, +0, `self` on success; `nil` when `obj` is `nil`).
 * @warning Aborts via `oop_fatal` according to the receiver class's `-init` contract (e.g. double
 * `init` on an `AutoreleasePool`).
 */
#define OBJECT_INIT(obj) send((obj), sel("init"))

/**
 * @brief Return the number of elements in an `Array` (`-count`).
 * @param arr Array receiver (`id` or `nil`).
 * @return Element count as `size_t` (`0` when `arr` is `nil`).
 * @warning Aborts via `oop_fatal` on non-`nil` `arr` without an active pool or wrong class.
 */
#define ARRAY_COUNT(arr) oop_sugar_detail_size_or_zero(send((arr), sel("count")))

/**
 * @brief Return the element at native C index `index` (`-objectAtIndex:`).
 * @param arr Array receiver (`id` or `nil`).
 * @param index C `size_t` index; boxed internally to a temporary `Number` that is immediately
 * released after the call (never autoreleased, no leak). A negative integer converted to `size_t`
 * becomes a huge value and aborts on bounds check.
 * @return Borrowed element `id` (+0), or `nil` when `arr` is `nil`. Index macro evaluates `arr` and
 * `index` exactly once each.
 * @warning Aborts via `oop_fatal` on out-of-range index (deterministic abort on `nil` `arr` never
 * occurs because `send(nil, ...)` returns `nil` before bounds check).
 */
#define ARRAY_OBJECT_AT_INDEX(arr, index) oop_sugar_detail_object_at_index((arr), (size_t)(index))

/**
 * @brief Append a non-`nil` object to an `Array` (`-addObject:`).
 * @param arr Array receiver (`id` or `nil`).
 * @param obj Element to retain and append (`id` non-`nil` for non-`nil` `arr`).
 * @warning Aborts via `oop_fatal` on non-`nil` `arr` when `obj` is `nil` or `arr` is not an Array.
 */
#define ARRAY_ADD_OBJECT(arr, obj) ((void)send((arr), sel("addObject:"), (obj)))

/**
 * @brief Replace an element at native C index `index` (`-replaceObjectAtIndex:withObject:`).
 * @param arr Array receiver (`id` or `nil`).
 * @param index C `size_t` index (boxed and released internally by the sugar helper).
 * @param obj Replacement object (`id`, must be non-`nil` for non-`nil` `arr`).
 * @warning Aborts via `oop_fatal` on out-of-range index, `nil` replacement, or wrong receiver
 * class.
 */
#define ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT(arr, index, obj)                                 \
    oop_sugar_detail_replace_object_at_index((arr), (size_t)(index), (obj))

/**
 * @brief Remove the element at native C index `index` (`-removeObjectAtIndex:`).
 * @param arr Array receiver (`id` or `nil`).
 * @param index C `size_t` index (boxed and released internally by the sugar helper).
 * @warning Aborts via `oop_fatal` on out-of-range index or wrong receiver class.
 */
#define ARRAY_REMOVE_OBJECT_AT_INDEX(arr, index)                                                   \
    oop_sugar_detail_remove_object_at_index((arr), (size_t)(index))

/**
 * @brief Remove all elements from an `Array` (`-removeAllObjects`).
 * @param arr Array receiver (`id` or `nil`).
 */
#define ARRAY_REMOVE_ALL_OBJECTS(arr) ((void)send((arr), sel("removeAllObjects")))

/**
 * @brief Test whether an `Array` contains an element by `isEqual:` (`-containsObject:`).
 * @param arr Array receiver (`id` or `nil`).
 * @param obj Element to search for (`id`, non-`nil` for non-`nil` `arr`).
 * @return `bool` (`false` when `arr` is `nil`).
 * @warning Aborts via `oop_fatal` if `obj` is `nil` with non-`nil` `arr`, or without an active
 * pool.
 */
#define ARRAY_CONTAINS_OBJECT(arr, obj)                                                            \
    oop_sugar_detail_bool_or_false(send((arr), sel("containsObject:"), (obj)))

/**
 * @brief Return the number of key-value pairs in a `Dictionary` (`-count`).
 * @param dict Dictionary receiver (`id` or `nil`).
 * @return Entry count as `size_t` (`0` when `dict` is `nil`).
 * @warning Aborts via `oop_fatal` on non-`nil` `dict` without an active pool or wrong class.
 */
#define DICT_COUNT(dict) oop_sugar_detail_size_or_zero(send((dict), sel("count")))

/**
 * @brief Look up a value by key (`-objectForKey:`).
 * @param dict Dictionary receiver (`id` or `nil`).
 * @param key Key object (`id`, or `nil` which returns `nil`).
 * @return Borrowed value `id` (+0) or `nil` if absent / `key` or `dict` is `nil`.
 */
#define DICT_OBJECT_FOR_KEY(dict, key) send((dict), sel("objectForKey:"), (key))

/**
 * @brief Insert or replace a value for a key (`-setObject:forKey:`).
 * @param dict Dictionary receiver (`id` or `nil`).
 * @param value Value to store (`id`, retained by the dictionary). **Value comes before key** to
 * preserve exact selector parameter order (`args[0]` is value).
 * @param key Key object (`id`, privately `-copy`ed by the dictionary).
 * @warning Aborts via `oop_fatal` on `nil` `value` or `nil` `key` with non-`nil` `dict`,
 * non-copyable key, or key callback mutating the dictionary.
 */
#define DICT_SET_OBJECT_FOR_KEY(dict, value, key)                                                  \
    ((void)send((dict), sel("setObject:forKey:"), (value), (key)))

/**
 * @brief Remove an entry for a key (`-removeObjectForKey:`).
 * @param dict Dictionary receiver (`id` or `nil`).
 * @param key Key object (`id`, or `nil` which is a no-op).
 */
#define DICT_REMOVE_OBJECT_FOR_KEY(dict, key)                                                      \
    ((void)send((dict), sel("removeObjectForKey:"), (key)))

/**
 * @brief Remove all entries from a `Dictionary` (`-removeAllObjects`).
 * @param dict Dictionary receiver (`id` or `nil`).
 */
#define DICT_REMOVE_ALL_OBJECTS(dict) ((void)send((dict), sel("removeAllObjects")))

/**
 * @brief Return an array of all keys in a `Dictionary` (`-allKeys`).
 * @param dict Dictionary receiver (`id` or `nil`).
 * @return New `Array` of retained keys as `id` (**+0 autoreleased**, order unspecified), `nil` if
 * `dict` is `nil`.
 * @warning Aborts via `oop_fatal` on non-`nil` `dict` without an active pool.
 */
#define DICT_ALL_KEYS(dict) send((dict), sel("allKeys"))

/**
 * @brief Return the byte length of a `String` (`-length`).
 * @param str String receiver (`id` or `nil`).
 * @return Byte count (excluding trailing NUL) as `size_t` (`0` when `str` is `nil`).
 * @warning Aborts via `oop_fatal` on non-`nil` `str` without an active pool or wrong class.
 */
#define STRING_LENGTH(str) oop_sugar_detail_size_or_zero(send((str), sel("length")))

/**
 * @brief Return the unsigned byte at native C index `index` (`-byteAt:`).
 * @param str String receiver (`id` or `nil`).
 * @param index C `size_t` byte index (boxed and released internally by the sugar helper).
 * @return Byte value in `0..255` as `int` (`0` when `str` is `nil` or result is `nil`). Evaluates
 * `str` and `index` once each; result is an independent autoreleased `Number` unboxed after the
 * index temporary is released.
 * @warning Aborts via `oop_fatal` on out-of-range index or without an active pool on non-`nil`
 * `str`.
 */
#define STRING_BYTE_AT(str, index) oop_sugar_detail_string_byte_at((str), (size_t)(index))

/**
 * @brief Append another `String`'s bytes to a mutable `String` (`-appendString:`).
 * @param str Mutable String receiver (`id` or `nil`).
 * @param other String object to append (`id`, must be non-`nil` String for non-`nil` `str`;
 * self-append `str == other` is supported).
 * @warning Aborts via `oop_fatal` when `other` is `nil` or not a `String` with non-`nil` `str`.
 */
#define STRING_APPEND_STRING(str, other) ((void)send((str), sel("appendString:"), (other)))

/**
 * @brief Begin an autorelease pool lifetime in the current `{ ... }` block (statement macro).
 *
 * Write as `POOL_NEW;`. Declares a block-local `id oop_sugar_pool_local` initialized via
 * `alloc` + `init` on `AutoreleasePool` (+1, pushed onto the runtime pool stack) so callers do not
 * have to invent a variable name. Pair with exactly one `POOL_DRAIN;` in the same `{ ... }` scope.
 *
 * Nesting rule: wrap each nested pool lifetime in its own `{ ... }` block so the inner
 * `oop_sugar_pool_local` shadows the outer one cleanly. Sequential pools in the same function must
 * also use separate `{ ... }` blocks (avoiding C redeclaration in the same scope). Do not define
 * your own variable named `oop_sugar_pool_local` in blocks using this macro. Never call `release`
 * on a pool (the runtime aborts on pool `-release`).
 *
 * Lifetime rule (ISO C11 limitation): do not `return` or `goto` out of the block between
 * `POOL_NEW;` and `POOL_DRAIN;` — C cannot run cleanup on early function exit. Skipping
 * `POOL_DRAIN;` leaves the pool active on the stack, causing a later outer pool `drain` to abort
 * via `oop_fatal`. Retain or copy escaping results into an outer variable before leaving the block
 * and `return` afterwards.
 *
 * @warning Aborts via `oop_fatal` on lifecycle misuse (e.g. non-top pool drain after early exit).
 */
#define POOL_NEW id oop_sugar_pool_local = oop_sugar_detail_pool_new()

/**
 * @brief Drain and destroy the pool opened by the paired `POOL_NEW;` (statement macro).
 *
 * Write as `POOL_DRAIN;`. Sends `-drain` to the block-local `oop_sugar_pool_local` (pops it from
 * the pool stack, releases pooled autoreleased objects, and releases the pool's own +1 reference,
 * destroying the pool) and then assigns `nil` to `oop_sugar_pool_local`. A second `POOL_DRAIN;` in
 * the same scope is therefore a safe no-op on `nil`. Must only be written in the lexical scope of
 * its matching `POOL_NEW;` (using it outside that scope fails to compile).
 */
#define POOL_DRAIN                                                                                 \
    do {                                                                                           \
        (void)send(oop_sugar_pool_local, sel("drain"));                                            \
        oop_sugar_pool_local = nil;                                                                \
    } while (0)

/** @} */

#endif
