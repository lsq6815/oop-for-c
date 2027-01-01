#ifndef OOP_OOP_PROPERTY_H
#define OOP_OOP_PROPERTY_H

#include "oop_types.h"

/**
 * @defgroup properties Properties and Fields
 * @brief Runtime field descriptors and auto-generated getter/setter methods.
 *
 * Every Property owns exactly one pointer-sized slot in instances of its owner class (there are no
 * storage-less properties and no separate ivar type). At finalization, slots are laid out in
 * property creation order starting at `superclass`'s `instance_size`. Getter and setter are
 * ordinary Method objects invoked via send(); setter accepts `nil` and returns `nil`, getter
 * returns a +0 value.
 * @{
 */

/**
 * @brief Declare a property (field) and generate its getter and setter methods.
 *
 * Getter selector is `name`; setter selector is `"set" + uppercase_first(name) + ":"` (for example
 * `name` produces `name` and `setName:`). Both Method objects get `returns_owned = 0` regardless of
 * the attribute bits. Setter behavior by `attrs`:
 * - `OOP_PROP_STRONG`: retain new value, store, release old (no-op if identical).
 * - `OOP_PROP_COPY`: send `copy` to new value, store result, release old.
 * - `OOP_PROP_WEAK`: store weak link without retaining; slot zeroes automatically on target death.
 * - `OOP_PROP_ASSIGN`: store raw pointer without retain/release (caller handles lifetime).
 *
 * @param cls Non-`nil` non-metaclass class that is not yet finalized.
 * @param name Property name matching `[a-z][A-Za-z0-9_]*` (starts with lowercase ASCII letter).
 * @param attrs Exactly one of `OOP_PROP_STRONG`, `OOP_PROP_WEAK`, `OOP_PROP_COPY`,
 * `OOP_PROP_ASSIGN`.
 * @return New Property handle (immortal, +0).
 * @warning Aborts if `cls` is a metaclass or already finalized, `attrs` is not a single bit, `name`
 * is invalid, `name` already exists in `cls` or any superclass, or `cls` already defines a method
 * with the getter or setter selector.
 */
Property class_addProperty(Class cls, const char *name, unsigned attrs);

/**
 * @brief Find a property on `cls` or along its superclass chain.
 * @param cls Non-`nil` Class object.
 * @param name Non-NULL NUL-terminated property name.
 * @return Property handle (immortal, +0) or `nil` if not found.
 * @warning Aborts if `cls` is not a class or `name` is NULL.
 */
Property class_getProperty(Class cls, const char *name);

/**
 * @brief Return the property name string.
 * @param p Valid non-`nil` Property handle.
 * @return Borrowed NUL-terminated name valid for program lifetime.
 * @warning Aborts if `p` is `nil` or not a Property object.
 */
const char *property_getName(Property p);

/**
 * @brief Return the attribute bit of a Property.
 * @param p Valid non-`nil` Property handle.
 * @return One of `OOP_PROP_STRONG`, `OOP_PROP_WEAK`, `OOP_PROP_COPY`, `OOP_PROP_ASSIGN`.
 * @warning Aborts if `p` is `nil` or not a Property object.
 */
unsigned property_getAttributes(Property p);

/**
 * @brief Return the byte offset of a Property's slot within an instance.
 * @param p Valid non-`nil` Property handle whose owning class has been finalized.
 * @return Non-negative byte offset (multiple of `sizeof(id)`).
 * @warning Aborts if `p` is invalid or its owning class is not yet finalized (call class_finalize()
 * first).
 */
size_t property_getOffset(Property p);

/**
 * @brief Return the auto-generated getter Method of a Property.
 * @param p Valid non-`nil` Property handle.
 * @return Getter Method handle (immortal, +0).
 * @warning Aborts if `p` is `nil` or not a Property object.
 */
Method property_getGetter(Property p);

/**
 * @brief Return the auto-generated setter Method of a Property.
 * @param p Valid non-`nil` Property handle.
 * @return Setter Method handle (immortal, +0).
 * @warning Aborts if `p` is `nil` or not a Property object.
 */
Method property_getSetter(Property p);

/** @} */

#endif
