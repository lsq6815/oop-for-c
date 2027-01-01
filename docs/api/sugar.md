@page api_sugar Optional Syntax Sugar

The optional umbrella header `<oop_sugar/oop_sugar.h>` provides 33 thin macro wrappers over
@ref messaging and the existing value entry points. It is **never** included by `<oop/oop.h>`: user
code opts in by including `<oop_sugar/oop_sugar.h>` directly. Core runtime dispatch, method caching
behavior (uncached), MRC ownership rules, and fail-fast `oop_fatal` behavior are completely unchanged.

## Runtime and pool preconditions

- Call `oop_runtime_init()` first (or use entry points that initialize lazily).
- **Active `AutoreleasePool` rule:** even when a scalar macro returns a native C `bool` or `size_t`,
  the underlying selector (`isEqual:`, `hash`, `count`, `length`, `retainCount`, `byteAt:`,
  `containsObject:`) allocates a boxed `Number` and autoreleases it into the innermost pool. Therefore
  calling scalar-returning sugar on a **non-`nil`** receiver **requires an active pool** and leaves
  temporary `Number` objects in that pool until it drains. Calling sugar on a `nil` receiver returns
  `nil` from `send` without running the IMP, so it needs **no** pool and returns `0`/`false` for scalars.
- **Input types:** every macro argument is an object handle `id` (including `Class` and `SEL`, which
  are `id` typedefs), except the explicitly documented `size_t` native index parameters. Existing C
  helpers (`box_*`, `unbox_*`, `box(v)`, `unbox_as`, `string_from_cstr`, `string_cstr`,
  `object_getClass`, `class_getSuperclass`) are already direct C entry points and are intentionally
  not wrapped.
- `dealloc` is deliberately excluded from sugar: never invoke `-dealloc` manually on a live object.

## Lowercase common sugar (12 macros)

Lowercase macros apply to **any** receiver object (including `Number`, `Pointer`, `String`, `Array`,
`Dictionary`, `Null`, pools, and user classes) through normal dynamic dispatch. Class-level `class`
and `superclass` selectors are not wrapped: use `object_getClass(obj)` and `class_getSuperclass(...)`.

| Macro | Selector | Parameter types | Return type | Ownership / notes |
|---|---|---|---|---|
| `retain(obj)` | `retain` | `obj`: `id` | `id` | `self` (+0, refcount +1). Aborts on pools per underlying IMP. |
| `release(obj)` | `release` | `obj`: `id` | `void` | Drops one +1 reference. Aborts on pools per underlying IMP. |
| `autorelease(obj)` | `autorelease` | `obj`: `id` | `id` | `self` (+0); needs active pool for non-immortal non-`nil` objects. |
| `retain_count(obj)` | `retainCount` | `obj`: `id` | `unsigned long long` | `nil` → `0`; immortal objects → `ULLONG_MAX`. Needs active pool on non-`nil` `obj`. |
| `copy(obj)` | `copy` | `obj`: `id` | `id` | **+1**, caller owns. Default `Object -copy` aborts if not overridden. |
| `description(obj)` | `description` | `obj`: `id` | `id` | `String*` (+0, usually autoreleased; borrowed self for `String`). |
| `hash(obj)` | `hash` | `obj`: `id` | `unsigned long long` | `nil` → `0`. Needs active pool on non-`nil` `obj`. |
| `equal(lhs, rhs)` | `isEqual:` | `lhs`, `rhs`: `id` | `bool` | `nil` → `false`. Aborts if non-`nil` result is not a `Number`. |
| `is_kind_of(obj, cls)` | `isKindOf:` | `obj`, `cls`: `id` (`cls` a Class) | `bool` | `nil` → `false`. |
| `is_member_of(obj, cls)` | `isMemberOf:` | `obj`, `cls`: `id` (`cls` a Class) | `bool` | `nil` → `false`. |
| `responds_to(obj, sel_obj)` | `respondsToSelector:` | `obj`, `sel_obj`: `id` (`sel_obj` a `SEL`) | `bool` | `nil` → `false`; `sel_obj` must be a Selector for non-`nil` `obj`. |
| `null()` | `null` (sent to `Null`) | none | `id` | Immortal `Null` singleton (+0), same as `null_object()`. |

Note on `null()`: standard C `<stddef.h>` defines the object-like macro `NULL`, so naming a macro
`NULL()` would collide with the standard macro and break `-Werror` builds. The Null singleton macro
is therefore lowercase `null()` (paired conceptually with `nil`).

## Uppercase construction and built-in class sugar (21 macros)

Uppercase prefixes map mechanical selector words to macro names (`ARRAY_OBJECT_AT_INDEX` ↔
`objectAtIndex:`, `DICT_SET_OBJECT_FOR_KEY` ↔ `setObject:forKey:`). Inherited `Object` protocol
methods use the lowercase common sugar above rather than duplicate class-prefixed aliases.

### Generic construction (`OBJECT_`)

| Macro | Selector | Parameter types | Return type | Ownership / notes |
|---|---|---|---|---|
| `OBJECT_ALLOC(cls)` | `alloc` | `cls`: Class (`id`) | `id` | **+1**, caller owns. Pair with `OBJECT_INIT`. |
| `OBJECT_NEW(cls)` | `new` | `cls`: Class (`id`) | `id` | **+1** (`alloc` + `init`), caller owns. |
| `OBJECT_INIT(obj)` | `init` | `obj`: `id` | `id` | `self` (+0). |

### Array (`ARRAY_`)

| Macro | Selector | Parameter types | Return type | Ownership / notes |
|---|---|---|---|---|
| `ARRAY_COUNT(arr)` | `count` | `arr`: `id` | `size_t` | `nil` → `0`. |
| `ARRAY_OBJECT_AT_INDEX(arr, index)` | `objectAtIndex:` | `arr`: `id`, `index`: `size_t` | `id` | Borrowed element (+0); `nil` → `nil`. |
| `ARRAY_ADD_OBJECT(arr, obj)` | `addObject:` | `arr`, `obj`: `id` | `void` | Array retains element; `obj` must not be `nil` for non-`nil` `arr`. |
| `ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT(arr, index, obj)` | `replaceObjectAtIndex:withObject:` | `arr`: `id`, `index`: `size_t`, `obj`: `id` | `void` | Selector argument order `(arr, index, obj)`. |
| `ARRAY_REMOVE_OBJECT_AT_INDEX(arr, index)` | `removeObjectAtIndex:` | `arr`: `id`, `index`: `size_t` | `void` | Bounds-checked by runtime. |
| `ARRAY_REMOVE_ALL_OBJECTS(arr)` | `removeAllObjects` | `arr`: `id` | `void` | Reentrancy-safe per `Array` implementation. |
| `ARRAY_CONTAINS_OBJECT(arr, obj)` | `containsObject:` | `arr`, `obj`: `id` | `bool` | Compares by `-isEqual:`; `nil` receiver → `false`. |

### Dictionary (`DICT_`)

| Macro | Selector | Parameter types | Return type | Ownership / notes |
|---|---|---|---|---|
| `DICT_COUNT(dict)` | `count` | `dict`: `id` | `size_t` | `nil` → `0`. |
| `DICT_OBJECT_FOR_KEY(dict, key)` | `objectForKey:` | `dict`, `key`: `id` | `id` | Borrowed value (+0); `nil` key → `nil`. |
| `DICT_SET_OBJECT_FOR_KEY(dict, value, key)` | `setObject:forKey:` | `dict`, `value`, `key`: `id` | `void` | **Value first, key second** — exact selector parameter order (`args[0]` is value). |
| `DICT_REMOVE_OBJECT_FOR_KEY(dict, key)` | `removeObjectForKey:` | `dict`, `key`: `id` | `void` | `nil` key is a no-op. |
| `DICT_REMOVE_ALL_OBJECTS(dict)` | `removeAllObjects` | `dict`: `id` | `void` | Clears table before releasing entries. |
| `DICT_ALL_KEYS(dict)` | `allKeys` | `dict`: `id` | `id` | New `Array` (**+0 autoreleased**), order unspecified. |

### String (`STRING_`)

| Macro | Selector | Parameter types | Return type | Ownership / notes |
|---|---|---|---|---|
| `STRING_LENGTH(str)` | `length` | `str`: `id` | `size_t` | Byte count (excludes trailing NUL); `nil` → `0`. |
| `STRING_BYTE_AT(str, index)` | `byteAt:` | `str`: `id`, `index`: `size_t` | `int` | Unsigned byte value `0..255`; `nil` receiver → `0`. |
| `STRING_APPEND_STRING(str, other)` | `appendString:` | `str`, `other`: `id` | `void` | `other` must be a String; self-append supported. |

### Paired pool lifetime macros (`POOL_`)

| Macro | Selector(s) | Form | Return / expansion | Semantics |
|---|---|---|---|---|
| `POOL_NEW` | `alloc` + `init` on `AutoreleasePool` | Object-like macro, use `POOL_NEW;` | Declares local variable | Declares `id oop_sugar_pool_local` in the current `{ ... }` block and pushes a new active pool (+1). |
| `POOL_DRAIN` | `drain` on the paired local pool | Object-like macro, use `POOL_DRAIN;` | Statement | Calls `-drain` (pops stack, drains pool objects, releases pool's own +1) and sets `oop_sugar_pool_local = nil`. |

## Native index argument lifetime rule

Selectors `objectAtIndex:`, `replaceObjectAtIndex:withObject:`, `removeObjectAtIndex:`, and `byteAt:`
take a boxed `Number` index at the IMP boundary. Their sugar macros accept a native C `size_t` instead
and expand to a `static inline` helper call `(arr, (size_t)(index)[, (obj)])`, which:

1. Boxes `index` with `box_ullong((unsigned long long)index)` (+1 `Number`).
2. Calls `send` with that index object.
3. Sends `release` to the temporary index `Number` **before returning** (so it never enters the pool
   and never leaks +1).
4. Returns the element/value result (for `STRING_BYTE_AT`, unboxing the independent autoreleased
   result `Number` to `int`).

Because each macro argument is passed to a function parameter, `arr` and `index` expressions are
evaluated **exactly once**. Passing a negative integer such as `-1` converts to a huge `size_t` and
fails the runtime bounds check with a deterministic `oop_fatal` abort.

## `POOL_NEW` / `POOL_DRAIN` rules and example

The pair shares a fixed block-local identifier `oop_sugar_pool_local` so callers do not need to invent
a pool variable name and the C compiler enforces lexical pairing:

- Pair each `POOL_NEW;` with a `POOL_DRAIN;` in the **same** `{ ... }` block. Writing `POOL_DRAIN` outside
  the scope of `POOL_NEW` is a compile-time error (undeclared identifier).
- Nest pools inside nested `{ ... }` blocks: the inner `oop_sugar_pool_local` shadows the outer one,
  and inner `POOL_DRAIN;` only drains the inner pool.
- Wrap sequential pools in the same function in separate `{ ... }` blocks so each declaration has its
  own lexical scope (placing two bare `POOL_NEW;` declarations side-by-side in one block is a C
  redeclaration error).
- After `POOL_DRAIN;`, the local handle is `nil`, so an accidental second `POOL_DRAIN;` in the same
  scope is a safe no-op. Do not use the pool after draining it.
- **Never `return` or `goto` out of the block between `POOL_NEW;` and `POOL_DRAIN;`.** Pure ISO C11 has
  no compiler cleanup hook to drain on early return. Skipping `POOL_DRAIN;` leaves the pool active on
  top of the runtime pool stack; a later outer pool `drain` then aborts with `AutoreleasePool drain must
  be called on the top pool`. Move escaping results to an outer variable via `retain`/`copy` (or
  autorelease into an outer pool), close the block, and then `return`.

```c
#include <oop/oop.h>
#include <oop_sugar/oop_sugar.h>

/* Build and return a +1 String built with temporary pool-owned objects. */
id make_greeting(void) {
    id result = nil;
    {
        POOL_NEW;
        id name = string_from_cstr("Ada"); /* +1 handed to pool via autorelease */
        autorelease(name);
        id text = string_from_cstr("Hello, "); /* +1 */
        autorelease(text);
        STRING_APPEND_STRING(text, name);

        result = copy(text); /* +1 independent copy survives pool drain */
        POOL_DRAIN;
    }
    return result; /* caller owns +1 result; release when done */
}
```

## Nil receiver summary

For any macro with a receiver parameter (lowercase object macros and class-prefixed instance macros):

- Object-returning macros return `nil` (from `send(nil, ...)`), without requiring an active pool
  (including index macros, which release their temporary index `Number` normally).
- `bool` macros return `false` and integer macros (`size_t` / `unsigned long long` / `int`) return `0`
  via the internal `static inline` helpers, without calling `unbox_*` on `nil`.
- `void` macros and `OBJECT_INIT` perform no work and safely return/produce nothing or `nil`.

Aborts for non-`nil` receivers are never masked by the `nil` fallback: bounds errors, non-`Number`
`isEqual:` results, non-`String` arguments to `STRING_APPEND_STRING`, non-Selector arguments to
`responds_to`, pool misuse, and unsupported `copy` all propagate straight to `oop_fatal`.

Related pages: @ref messaging, @ref boxing, @ref api_memory_rules, @ref api_base_classes.
