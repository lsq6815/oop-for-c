#ifndef OOP_OOP_TYPES_H
#define OOP_OOP_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @defgroup handles_types Handles, Types, and Ownership Flags
 * @brief Object handles, method signature, runtime constants, and property attributes.
 * @{
 */

/**
 * @brief Universal object handle pointing to the opaque object header.
 *
 * Every runtime object (instances, classes, selectors, methods, properties) is referenced by an
 * `id` or one of its typedef aliases. The special value `nil` (`((id)0)`) is the null handle.
 */
typedef struct oop_object *id;
/** @brief Handle to a class or metaclass object (represented at runtime by `id`). */
typedef id Class;
/** @brief Handle to an interned Selector object (represented at runtime by `id`). */
typedef id SEL;
/** @brief Handle to a Method object (represented at runtime by `id`). */
typedef id Method;
/** @brief Handle to a Property (field descriptor) object (represented at runtime by `id`). */
typedef id Property;

/**
 * @brief Uniform signature of every method implementation (IMP).
 *
 * @param self The receiver object. When invoked via send(), never `nil` (send(nil, ...) returns
 * `nil` without calling the IMP). May also be a `Class` when the IMP is a class method.
 * @param cmd The Method object actually found by lookup (not necessarily the one first referenced),
 * carrying `method_getName(cmd)`, `method_getOwner(cmd)`, and `method_returnsOwned(cmd)`. Pass
 * `cmd` to sendSuper() so chained `super` calls continue from the right superclass.
 * @param args Array of `argc` object arguments (`id` or `nil` values only). Only valid for the
 * duration of the call; retain any argument that must outlive it.
 * @param argc Argument count; always equals `sel_getArity(method_getName(cmd))`, which is the
 * number of `:` characters in the selector name. Method bodies may ignore it with `(void)argc;`
 * when fixed.
 *
 * Methods with no meaningful result return `nil`. See @ref method_returnsOwned for +1 rules.
 */
typedef id (*IMP)(id self, Method cmd, const id *args, size_t argc);

/** @brief Null object handle (`((id)0)`). Sending a message to `nil` returns `nil`. */
#define nil ((id)0)

/** @brief Derive `returns_owned` from the selector's first word (`alloc`, `new`, `copy`,
 * `mutableCopy`). */
#define OOP_OWNERSHIP_AUTO (-1)
/** @brief Method returns +0 (borrowed or autoreleased object; caller does not own a reference). */
#define OOP_RETURNS_NOT_OWNED 0
/** @brief Method returns +1 (caller owns a reference and must `release` or `autorelease` once). */
#define OOP_RETURNS_OWNED 1

/**
 * @brief Property (field) ownership attributes.
 *
 * Exactly one of these four values must be passed as `attrs` to class_addProperty().
 */
enum {
    OOP_PROP_STRONG = 1u
        << 0,                /**< Setter retains new value and releases old; released in dealloc. */
    OOP_PROP_WEAK = 1u << 1, /**< Non-owning zeroing weak reference; becomes nil on target death. */
    OOP_PROP_COPY = 1u << 2, /**< Setter sends `copy` to new value; released in dealloc. */
    OOP_PROP_ASSIGN = 1u << 3 /**< Setter stores pointer directly without retain or release. */
};

/** @} */

#endif
