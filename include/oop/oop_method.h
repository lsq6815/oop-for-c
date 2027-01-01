#ifndef OOP_OOP_METHOD_H
#define OOP_OOP_METHOD_H

#include "oop_types.h"

/**
 * @defgroup selectors Selectors
 * @brief Interned method names with arity determined by colon count.
 * @{
 */

/**
 * @brief Intern a selector name and return its unique, immortal Selector object.
 *
 * Repeated calls with the same string return the exact same `SEL` pointer. The arity is computed
 * as the number of `:` characters anywhere in `name`.
 *
 * @param name Non-empty NUL-terminated selector name (e.g. `"setObject:forKey:"`).
 * @return Interned Selector (`SEL`, immortal, +0).
 * @warning Aborts if `name` is `NULL` or empty.
 */
SEL sel_registerName(const char *name);

/**
 * @brief Return the NUL-terminated name string of a selector.
 * @param sel Valid non-`nil` Selector handle.
 * @return Borrowed string pointer valid for the lifetime of the program.
 * @warning Aborts if `sel` is `nil` or not a Selector object.
 */
const char *sel_getName(SEL sel);

/**
 * @brief Return the arity (number of `:` characters) of a selector.
 * @param sel Valid non-`nil` Selector handle.
 * @return Argument count expected by methods for this selector.
 * @warning Aborts if `sel` is `nil` or not a Selector object.
 */
size_t sel_getArity(SEL sel);

/**
 * @brief Convenience macro wrapping sel_registerName().
 * @param name C string literal or expression for the selector name.
 * @return Interned immortal `SEL` (+0).
 */
#define sel(name) sel_registerName(name)

/** @} */

/**
 * @defgroup methods Methods and Implementations
 * @brief Adding, replacing, and querying methods and their ownership flags.
 * @{
 */

/**
 * @brief Look up a Method along the class/metaclass superclass chain.
 * @param cls Non-`nil` starting class or metaclass.
 * @param name Non-`nil` Selector handle.
 * @return Matching Method handle (immortal, +0) or `nil` if not found.
 * @warning Aborts if `cls` or `name` is invalid.
 */
Method class_getMethod(Class cls, SEL name);

/**
 * @brief Look up the function pointer implementation for a selector.
 * @param cls Non-`nil` starting class or metaclass.
 * @param name Non-`nil` Selector handle.
 * @return `IMP` function pointer, or `NULL` if no method matches.
 * @warning Aborts if `cls` or `name` is invalid.
 */
IMP class_getMethodImplementation(Class cls, SEL name);

/**
 * @brief Add a method to a class's own method table (usable before and after finalization).
 *
 * Inherited methods are shadowed, not duplicates; only methods in `cls`'s own table conflict.
 * To install a class method, either pass the metaclass here or use class_addClassMethod().
 *
 * @param cls Non-`nil` class or metaclass object.
 * @param name Non-`nil` Selector handle. Its colon count must match the IMP's argument usage.
 * @param imp Non-NULL IMP function pointer.
 * @param returns_owned `OOP_OWNERSHIP_AUTO`, `OOP_RETURNS_NOT_OWNED`, or `OOP_RETURNS_OWNED`.
 * With `OOP_OWNERSHIP_AUTO`, returns +1 iff the selector's first word (text before the first `:`,
 * or the whole name if none) is exactly `alloc`, `new`, `copy`, or `mutableCopy`; otherwise +0.
 * @warning Aborts if `cls`/`name`/`imp` is invalid, `returns_owned` is not one of the three allowed
 * values, or `cls` already has a method with that exact selector in its own table.
 */
void class_addMethod(Class cls, SEL name, IMP imp, int returns_owned);

/**
 * @brief Add a class method on `cls` by installing it on `cls`'s metaclass.
 * @param cls Non-`nil` non-metaclass Class object.
 * @param name Non-`nil` Selector handle.
 * @param imp Non-NULL IMP function pointer.
 * @param returns_owned Ownership mode (`OOP_OWNERSHIP_AUTO`, `OOP_RETURNS_OWNED`,
 * `OOP_RETURNS_NOT_OWNED`).
 * @warning Aborts on the same conditions as class_addMethod(), or if `cls` is itself a metaclass.
 */
void class_addClassMethod(Class cls, SEL name, IMP imp, int returns_owned);

/**
 * @brief Replace an existing own method or add a new one (before or after finalization).
 *
 * Only `cls`'s own method table is searched: an inherited method is not replaced on the superclass,
 * a new override is added to `cls` instead. Takes effect immediately on existing instances.
 *
 * @param cls Non-`nil` class or metaclass object.
 * @param name Non-`nil` Selector handle.
 * @param imp Non-NULL IMP function pointer.
 * @param returns_owned Ownership mode (`OOP_OWNERSHIP_AUTO`, `OOP_RETURNS_OWNED`,
 * `OOP_RETURNS_NOT_OWNED`).
 * @warning Aborts if `cls` or `name` is invalid, `imp` is NULL, or `returns_owned` is invalid.
 */
void class_replaceMethod(Class cls, SEL name, IMP imp, int returns_owned);

/**
 * @brief Return the selector name associated with a Method.
 * @param m Valid non-`nil` Method handle.
 * @return Selector (`SEL`, immortal, +0).
 * @warning Aborts if `m` is `nil` or not a Method object.
 */
SEL method_getName(Method m);

/**
 * @brief Return the implementation function pointer of a Method.
 * @param m Valid non-`nil` Method handle.
 * @return Non-NULL `IMP` pointer.
 * @warning Aborts if `m` is `nil` or not a Method object.
 */
IMP method_getImplementation(Method m);

/**
 * @brief Return the class or metaclass on which a Method is installed.
 * @param m Valid non-`nil` Method handle.
 * @return Owning Class (for instance methods) or metaclass (for class methods).
 * @warning Aborts if `m` is `nil` or not a Method object.
 */
Class method_getOwner(Method m);

/**
 * @brief Return the resolved +1/+0 ownership flag of a Method.
 * @param m Valid non-`nil` Method handle.
 * @return `OOP_RETURNS_OWNED` (1) or `OOP_RETURNS_NOT_OWNED` (0); never `OOP_OWNERSHIP_AUTO` here.
 * @warning Aborts if `m` is `nil` or not a Method object.
 */
int method_returnsOwned(Method m);

/** @} */

#endif
