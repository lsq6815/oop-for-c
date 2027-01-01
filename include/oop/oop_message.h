#ifndef OOP_OOP_MESSAGE_H
#define OOP_OOP_MESSAGE_H

#include "oop_types.h"

/**
 * @defgroup messaging Message Dispatch
 * @brief Dynamic message sending to instances and classes.
 *
 * Only object pointers (`id`, `Class`, `SEL`, `Method`, `Property`, or `nil`) may cross `send` as
 * arguments or return values. Box primitive values via the boxing functions in @ref boxing.
 * @{
 */

/**
 * @brief Send a message to `receiver` with `argc` object arguments.
 *
 * Argument count is fixed by `sel_getArity(name)` (the number of `:` in `name`); pass exactly that
 * many `id` values in the `...` list. Returns `nil` immediately if `receiver` is `nil` (without
 * even inspecting `name` or reading variadic arguments). Performs an uncached superclass-chain
 * lookup each time, so runtime method additions/replacements take effect immediately.
 *
 * @param receiver Object or class handle, or `nil`.
 * @param name Selector handle identifying the method (its colon count sets the argument count).
 * @param ... Exactly `sel_getArity(name)` arguments, each an `id` (or `nil`).
 * @return Result object returned by the IMP, or `nil` when `receiver` is `nil`. Ownership (+1 vs
 * +0) follows `method_returnsOwned()` of the resolved Method: +0 results that are newly created
 * objects are autoreleased and require an active AutoreleasePool.
 * @warning Aborts (`oop: ...` on stderr, then `abort()`) when `receiver` is non-`nil` and `name` is
 * `nil`, when the selector is unrecognized on the receiver's class chain, or when the IMP aborts.
 */
id send(id receiver, SEL name, ...);

/**
 * @brief Send a message starting lookup from the superclass of the current method's owner.
 *
 * Intended for use inside an IMP to invoke a superclass implementation. Start class is
 * `class_getSuperclass(method_getOwner(cmd))`; the Method found by lookup is passed as the new
 * `cmd` to its IMP so further `sendSuper` calls walk upward correctly. For class methods (`cmd`
 * owned by a metaclass), lookup starts at the superclass of that metaclass.
 *
 * @param receiver Current `self` (`nil` returns `nil` immediately).
 * @param cmd Current method's `cmd` parameter (the Method actually being executed). Must be a
 * Method.
 * @param name Selector handle for the superclass message.
 * @param ... Exactly `sel_getArity(name)` arguments, each an `id` (or `nil`).
 * @return Return value of the superclass implementation, or `nil` if `receiver` is `nil`.
 * @warning Aborts if `cmd` is `nil` or not a Method, `name` is `nil` (with non-`nil` receiver), or
 * no superclass implementation of `name` exists above `method_getOwner(cmd)`.
 */
id sendSuper(id receiver, Method cmd, SEL name, ...);

/** @} */

#endif
