@page api_memory_rules Memory Management, Pools, and Failure Rules

This page defines the cross-cutting contracts that apply to C API calls and selectors alike.

## Ownership conventions (+1 and +0)

Reference counts are plain `size_t` integers. The runtime is strictly **single-threaded**: there
are no locks, atomics, or internal thread-safety guarantees.

- **+1 (owned)**: the caller owns one reference and must eventually balance it with exactly one
  `release` or `autorelease`. Returned by `box_*()`, `string_from_cstr()`, `string_from_bytes()`,
  `alloc`, `new`, `copy`, and any method whose resolved `method_returnsOwned()` is
  `OOP_RETURNS_OWNED`.
- **+0 (not owned)**: the caller does not own a reference. +0 results are either **borrowed**
  (owned by someone else, e.g. a getter result or `objectAtIndex:`) or **autoreleased** (owned by
  the current innermost autorelease pool, e.g. `isEqual:` results or `description` on non-String
  classes). Never `release` a +0 result. To keep it beyond its current owner's lifetime or pool
  drain, `retain` it (giving yourself a +1 that you later release).
- **Family naming rule (`OOP_OWNERSHIP_AUTO`)**: a method defaults to +1 only when the selector's
  **first word** (everything before the first `:`, or the whole name if there is no colon) is
  **exactly** `alloc`, `new`, `copy`, or `mutableCopy`. Names such as `newValue:`, `allocate:`, or
  `copyWithFoo:` default to +0. Pass `OOP_RETURNS_OWNED` or `OOP_RETURNS_NOT_OWNED` explicitly to
  override the default.

**The runtime records ownership flags; it cannot enforce balance in C.** Calling `release` on a
+0 object or forgetting to release a +1 object leaks or over-releases just as in classic MRC.

### Passing +1 objects as arguments

Passing a +1 object to a strong/copy property setter, `addObject:`, or `setObject:forKey:` does
**not** transfer the caller's +1 to the callee. The callee retains or copies a reference for its
own storage, and the caller must still release (or autorelease) its own +1.

```c
id s = string_from_cstr("owned"); /* +1, caller's reference */
send(person, sel("setName:"), s); /* strong setter retains its own reference */
send(s, sel("release"));          /* caller releases its own +1: still required */
```

### Method implementer responsibilities

Inside an IMP, match what `method_returnsOwned(cmd)` promises:

- **+1 family method**: return a non-autoreleased +1 object (e.g. from `string_from_cstr()`,
  `box_int()`, `copy`, or `retain`).
- **+0 method returning a newly created object**: call `autorelease` on it (requires an active
  `AutoreleasePool`) and return it, or use a C helper that returns an autoreleased result.
- **+0 method returning an existing/borrowed object**: return it without changing its reference count.
- **Mutators / setters / `release` / `drain`**: return `nil`. `init` returns `self` (or handles a
  replacement object by balancing `self` itself). `retain` and `autorelease` return `self`.

## Immortal objects

The following objects are flagged immortal and are never deallocated:

- All class objects and metaclasses (including all built-in `extern Class` globals).
- Every `SEL` (Selector object), every `Method` object, and every `Property` object.
- The `Null` singleton (`null_object()`).

For immortal objects, `retain` and `release` are no-ops, `retainCount` returns an autoreleased
`Number` wrapping `ULLONG_MAX`, and sending `dealloc` explicitly **aborts**. Autoreleasing an
immortal object or `nil` is a harmless no-op even when no autorelease pool is active.

## Destruction sequence and `dealloc`

When an ordinary object's reference count drops from 1 to 0 via `release` (or pool `drain`):

1. Its reference count becomes 0.
2. **All weak links pointing to this object** have their target set to `nil` and are unlinked from
   its incoming-weak list, so weak holders immediately read `nil`.
3. `dealloc` is dispatched normally through the class chain (so user overrides run).
4. Root `Object -dealloc` walks the class chain and cleans every Property slot:
   - `OOP_PROP_STRONG` and `OOP_PROP_COPY`: slot is set to `nil` first, then the old value is released.
   - `OOP_PROP_WEAK`: link is unlinked from the target's weak list if still live, freed, and slot cleared.
   - `OOP_PROP_ASSIGN`: slot is simply cleared to `nil` (never released).
5. The object's memory is freed.

Rules for overriding `-dealloc` in user classes:

- Always chain upward with `sendSuper(self, cmd, sel("dealloc"))` and `return` its result (or return
  `nil` after calling it). Do not free the instance memory yourself; root `Object` does that.
- Do not `retain` `self` during `dealloc` (its reference count is 0; doing so aborts).
- Strong-reference cycles are not collected automatically; break cycles with `OOP_PROP_WEAK` (or
  manual `nil` assignment) just as in MRC Objective-C.

## Zeroing weak properties

`OOP_PROP_WEAK` stores a weak link rather than a strong pointer. The setter never retains or
releases the target, accepts `nil` to clear the link, and a getter for that property returns the
current target or `nil` once the target has been deallocated. Weak references to immortal objects
(classes, selectors, the `Null` singleton) never become `nil`.

`OOP_PROP_ASSIGN` by contrast is an unsafe unretained pointer: the slot is **not** zeroed when the
target dies, so reading a dangling `assign` field and messaging it is undefined.

## Autorelease pools (`AutoreleasePool`)

A `AutoreleasePool` maintains a stack of autoreleased objects (`autorelease` simply hands one of the
object's existing +1 obligations to the innermost pool **without** changing the reference count).

Lifecycle rules:

1. Create and push a pool with `send(AutoreleasePool, sel("new"))` or
   `send(send(AutoreleasePool, sel("alloc")), sel("init"))`. `init` pushes it on the global pool
   stack and marks it active.
2. Pools nest strictly in LIFO order. End the innermost pool by sending `drain`:
   - `drain` first pops the pool off the stack and marks it inactive (so `dealloc` bodies triggered
     during draining that call `autorelease` put those new autoreleases into the *outer* pool).
   - It releases pooled objects in the order they were added.
   - It frees the pool's buffer and releases the pool's own initial +1 reference — so the pool
     object itself is deallocated. `drain` returns `nil`.
   - **Never use a pool variable after `drain`.** Never call `release` on a pool to end its scope.
3. Calling `retain`, `release`, `autorelease`, or a second `init` on an active pool **aborts**, as does
   calling `drain` on an inactive pool or on a pool that is not currently the top of the pool stack.
4. Sending `autorelease` to a non-immortal, non-`nil` object **aborts** when no pool is active.
   Consequently, any method returning a newly created `+0` autoreleased object (including built-in
   `count`, `hash`, `isEqual:`, `length`, `retainCount`, `allKeys`, and non-String `description`)
   **requires an active autorelease pool** at call time.

## Fail-fast error model and `nil` rules

Contract violations call an internal fatal reporter (`oop_fatal`) that prints

```text
oop: <diagnostic message>
```

to `stderr` and calls `abort()`. There are no exceptions, no error codes, and no recoverable error
objects. Common fatal conditions:

- Unrecognized selector sent to a non-`nil` receiver; `sendSuper` unable to find a superclass method.
- `nil` selector to non-`nil` receiver, or `sendSuper` with an invalid `cmd` Method.
- `alloc` on a metaclass, abstract class (`Value`), or INTERNAL class (`Null`, `SelectorClass`,
  `MethodClass`, `PropertyClass`); subclassing a metaclass or INTERNAL class.
- `class_addProperty` after finalization, with an invalid name/attribute bit, duplicate name, or
  colliding accessor selector; `class_addMethod` duplicating a selector already in the same class's
  own table; invalid `returns_owned` flag; NULL `IMP`.
- Class name duplication, empty class name, or empty selector name.
- Reference count misuse: `retain` or `release` when reference count is already 0, or explicit
  `dealloc` on an immortal object.
- Autorelease pool misuse (no pool for non-immortal autorelease, non-LIFO `drain`, `retain`/`release`
  on a pool, `init` twice on an active pool, pool deallocated without `drain`).
- Built-in method argument type errors, forbidden `nil` arguments, or out-of-range indices.
- Boxed value type mismatch (`unbox_*` on non-Number, `unbox_ptr` on non-Pointer, `string_cstr` on
  non-String), key mutation of a `Dictionary` during key callbacks, and out-of-memory.

### Where `nil` is allowed

`send(nil, anything, ...)` and `sendSuper(nil, cmd, anything, ...)` return `nil` immediately without
looking up the selector or touching variadic arguments. Passing `nil` as an **argument** is allowed
only where explicitly documented:

| API / selector | Behavior with `nil` argument |
|---|---|
| Property setters (all four attribute kinds) | `nil` is accepted (clears strong/copy, clears weak link, clears assign); returns `nil` |
| `objectForKey:` | Returns `nil` |
| `removeObjectForKey:` | No-op; returns `nil` |
| `isEqual:` (all built-in classes) | Returns `Number` 0 (false, autoreleased); never aborts for `nil` |
| `isKindOf:` / `isMemberOf:` | `nil` returns `Number` 0 (false); a non-`nil` non-Class argument aborts |
| `copy` invoked internally on a `nil` property value | Returns `nil` via `send` nil-receiver rule |

For all other built-in selector parameters, `nil` (like a wrong object type) triggers `oop_fatal`.
