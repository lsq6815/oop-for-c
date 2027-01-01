#ifndef OOP_OOP_CLASS_H
#define OOP_OOP_CLASS_H

#include "oop_types.h"

/**
 * @defgroup builtin_classes Built-in Class Objects
 * @brief Global handles to built-in classes and metaclasses, valid after runtime initialization.
 *
 * All built-in class objects and their metaclasses are immortal and finalized before
 * oop_runtime_init() returns. Passing a metaclass (e.g. `ObjectMeta`) or `nil` to APIs expecting a
 * non-metaclass may abort. `Value` is abstract (`alloc` aborts); `Null`, `SelectorClass`,
 * `MethodClass`, and `PropertyClass` are marked INTERNAL and cannot be allocated or subclassed.
 * @{
 */

/** @brief Root class; provides MRC memory management, identity equality, and default `copy` abort.
 */
extern Class Object;
/** @brief Metaclass of `Object`; stores class methods such as `alloc`, `new`, `class`,
 * `superclass`. */
extern Class ObjectMeta;
/** @brief Abstract base class for value types; requires `isEqual:`, `hash`, `copy`, `description`.
 */
extern Class Value;
/** @brief Concrete value class boxing `long long`, `unsigned long long`, or `double`. */
extern Class Number;
/** @brief Concrete value class boxing a `void *` pointer (including `NULL`). */
extern Class Pointer;
/** @brief Singleton placeholder class (`null_object()`); INTERNAL, cannot be `alloc`'d. */
extern Class Null;
/** @brief Mutable byte string class (length + trailing NUL; embedded NUL bytes supported). */
extern Class String;
/** @brief Mutable ordered collection of non-`nil` objects (retains elements). */
extern Class Array;
/** @brief Mutable hash map from copied keys to retained values (neither may be `nil`). */
extern Class Dictionary;
/** @brief Scope-based autorelease pool class, managed by `init` and `drain`. */
extern Class AutoreleasePool;
/** @brief INTERNAL descriptor class for Selector instances (immortal, not directly allocatable). */
extern Class SelectorClass;
/** @brief INTERNAL descriptor class for Method instances (immortal, not directly allocatable). */
extern Class MethodClass;
/** @brief INTERNAL descriptor class for Property instances (immortal, not directly allocatable). */
extern Class PropertyClass;

/** @} */

/**
 * @defgroup runtime_queries Startup, Class Queries, and Finalization
 * @brief Runtime initialization, introspection, class creation, and layout finalization.
 * @{
 */

/**
 * @brief Initialize the runtime and install all built-in classes and methods.
 *
 * Idempotent and safe to call multiple times. Most public entry points call this lazily on first
 * use, so explicit startup is optional. Must be called on a single thread; the runtime has no
 * locks and is not thread-safe.
 */
void oop_runtime_init(void);

/**
 * @brief Return the class (`isa`) of an object or metaclass.
 * @param obj Object handle, `Class`, or `nil`.
 * @return The class of `obj`, or `nil` when `obj` is `nil`. Never aborts.
 */
Class object_getClass(id obj);

/**
 * @brief Return the immutable name string of a class or metaclass.
 * @param cls Non-`nil` class object.
 * @return Borrowed NUL-terminated string owned by the class (never needs freeing).
 * @warning Aborts via `oop_fatal` if `cls` is `nil` or not a class object.
 */
const char *class_getName(Class cls);

/**
 * @brief Return the superclass of a class or metaclass.
 * @param cls Non-`nil` class object.
 * @return Superclass handle, or `nil` for root `Object` or root `ObjectMeta`.
 * @warning Aborts if `cls` is `nil` or not a class object.
 */
Class class_getSuperclass(Class cls);

/**
 * @brief Return the metaclass of a class or metaclass object (`object_getClass(cls)`).
 * @param cls Non-`nil` class object.
 * @return Metaclass handle.
 * @warning Aborts if `cls` is `nil` or not a class object.
 */
Class class_getMetaclass(Class cls);

/**
 * @brief Return the instance byte size of a class, finalizing it first if necessary.
 * @param cls Non-`nil` non-metaclass class (also valid on metaclasses, returning header size).
 * @return Instance size in bytes (always at least the object header size).
 * @warning Aborts if `cls` is invalid or finalization fails (e.g. missing abstract requirements).
 */
size_t class_getInstanceSize(Class cls);

/**
 * @brief Query whether a class has completed finalization.
 * @param cls Non-`nil` class object.
 * @return Non-zero if finalized, 0 otherwise.
 * @warning Aborts if `cls` is `nil` or not a class object.
 */
int class_isFinalized(Class cls);

/**
 * @brief Create a new user class and its paired metaclass.
 *
 * The class starts unfinalized with no methods or properties and inherits from `superclass`.
 * Its metaclass is named `"<name>Meta"`, inherits from `class_getMetaclass(superclass)`, and
 * inherits metaclass superclass links from `ObjectMeta`. Both are immortal (+0, no `release`
 * needed). Class names are global and permanent; names are never reclaimed.
 *
 * @param name Non-empty, globally unique NUL-terminated class name. Copy is stored internally.
 * @param superclass Non-`nil` non-metaclass, non-INTERNAL class to inherit from (e.g. `Object`).
 * @return Newly created Class handle (immortal, +0).
 * @warning Aborts on empty/NULL `name`, duplicate class or metaclass name, `nil` or metaclass
 * `superclass`, or an INTERNAL `superclass` (such as `Null` or `PropertyClass`).
 */
Class class_create(const char *name, Class superclass);

/**
 * @brief Finalize a class layout and check abstract superclass requirements.
 *
 * Computes field `Property.offset` values starting after `superclass`'s `instance_size` and sets
 * `instance_size`. Finalizes unfinalized superclasses recursively. Idempotent; a second call is a
 * no-op. Also called automatically on first `alloc` or `class_getInstanceSize()`.
 *
 * After finalization, class_addProperty() is forbidden, but methods may still be added or replaced
 * with immediate effect (the runtime uses no method cache).
 *
 * @param cls Class object to finalize. Metaclasses are simply marked finalized.
 * @warning Aborts if `cls` is invalid, if an abstract superclass requirement (e.g. `Value`'s
 * `isEqual:`, `hash`, `copy`, `description`) is not implemented below that abstract class, or if
 * the computed instance size is smaller than the object header.
 */
void class_finalize(Class cls);

/** @} */

#endif
