#ifndef OOP_OOP_H
#define OOP_OOP_H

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
