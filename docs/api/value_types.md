@page api_value_types Value Types: Value, Number, Pointer, and Null

## `Value` abstract base class

`Value` is marked `OOP_CLASS_ABSTRACT` (internal flag). It has **no method implementations of its own**
and cannot be allocated (`send(Value, sel("alloc"))` aborts).

At class finalization (explicit `class_finalize()` or automatic finalization on first `alloc`), every
subclass of `Value` must have methods for all four required selectors somewhere on its chain **between
itself and `Value`** (inclusive of itself, exclusive of `Value`):

- `isEqual:` (arity 1)
- `hash` (arity 0)
- `copy` (arity 0)
- `description` (arity 0)

Missing any of them aborts finalization with `oop: class ... does not implement required selector ...`.
User classes can subclass `Value` (it is ABSTRACT, not INTERNAL) and inherit from an intermediate
`Value` subclass that already supplies those methods.

When implementing `isEqual:` and `hash` for custom value classes, keep them consistent: equal objects
must produce equal `hash` values (unboxed as `unsigned long long` via `unbox_ullong()` when used as
Dictionary keys).

## `Number`

`Number` is the sole numeric class and a concrete `Value` subclass. There are no arithmetic selectors
(`+`, `-`, etc.); arithmetic is done in C after `unbox_*` and re-boxed with `box_*`. Primitive values
never cross `send` directly.

### Internal storage kinds

One `Number` instance holds one of three tagged representations:

| Kind | Stored C type | Produced by |
|---|---|---|
| Signed | `long long` | `box_bool` (0 or 1), `box_short`, `box_int`, `box_long`, `box_llong` |
| Unsigned | `unsigned long long` | `box_ushort`, `box_uint`, `box_ulong`, `box_ullong` |
| Double | `double` | `box_float` (converted to `double`), `box_double` |

All `box_*` functions return **+1** (the caller owns the reference and must release or autorelease it).
They do not autorelease on the caller's behalf.

### `Number` selectors

`Number` inherits `Object` methods (`init`/`alloc` work but zero-initialized raw `Number` without boxing
is not a supported construction path — always construct via `box_*`) and implements:

| Selector (`-`) | Parameters | Return value & ownership | Behavior |
|---|---|---|---|
| `isEqual:` | `args[0]`: Number (any other object or `nil` returns false) | Autoreleased `Number` bool (**+0**) | Mathematical value equality (see rules below). Requires active pool. |
| `hash` | none | Autoreleased `Number` (`unsigned long long`) (**+0**) | Hash consistent with mathematical equality across storage kinds. Requires active pool. |
| `description` | none | Autoreleased `String` (**+0**) | Signed integers formatted with `%lld`, unsigned with `%llu`, doubles with `%.17g` (no trailing decimal point forced for integer-valued doubles — `1.0` formats as `"1"`). Requires active pool. |
| `copy` | none | `self` after `retain` (**+1**) | Numbers are value-like; copy returns the same instance with a new +1 retain. |

### Equality and hash consistency rules

`isEqual:` compares **mathematical values**, not raw storage kinds:

- Signed vs. unsigned integers compare exactly, with negative signed values never equal to any
  unsigned value.
- Two integer-backed `Number`s compare their exact integer values.
- Integer vs. `double`: compares exact integer equality **only** when the double is finite, has no
  fractional part, and lies within the integer's exact range — so large 64-bit integers are never
  reported equal to a rounded double that merely looks close (e.g. `9007199254740993` is not equal to
  the double `9007199254740992.0`).
- `double` vs. `double`: `NaN` is never equal to anything, **including itself**; `+0.0` and `-0.0`
  compare equal (and both equal integer `0`).
- `hash` maps any two equal `Number`s to the same hash: integral doubles in 64-bit integer range hash
  like their exact integer value, `-0.0` normalizes to `0`'s hash, and other doubles hash their bit
  pattern.

### Unboxing conversion rules (`unbox_*`)

All `unbox_*` functions (in @ref boxing) accept a `Number` **or any `Number` subclass** and abort on
`nil` or non-`Number` objects. Conversion never relies on undefined C overflow behavior:

- **Integer to integer**: truncates to the target width modulo `2^N` and interprets two's complement
  for signed targets (e.g. `unbox_uint` of `box_int(-1)` yields `UINT_MAX`).
- **`bool`**: false iff stored value equals `0` or `0.0`; `NaN` unboxes to `true` because `NaN != 0.0`.
- **Double to integer**: truncates toward zero. `NaN` maps to `0`. Values outside the target type's
  range clamp to `MIN`/`MAX` (for unsigned targets, values `<= 0` map to `0`).
- **Integer to floating point**: converts to `double` per C rules; `unbox_float` further converts to
  `float`, clamping finite magnitudes above `FLT_MAX` to `+FLT_MAX` or `-FLT_MAX` while preserving
  `NaN` and infinities.

### Type-dispatching convenience macros (`box` / `unbox_as`)

For callers who prefer type dispatch at the call site, `oop_value.h` (via `<oop/oop.h>`) provides two
pure ISO C11 `_Generic` macros (in @ref boxing). They only expand to the C functions above — no GNU
extensions and no change to conversion rules.

The two macros support the **exact same 12 types** (plus typedefs aliasing them, such as `size_t`,
`int64_t`, `uint64_t`): `bool`, `short`, `unsigned short`, `int`, `unsigned int`, `long`,
`unsigned long`, `long long`, `unsigned long long`, `float`, `double`, and `void *` (`box_ptr` /
`unbox_ptr`). Each `box(v)` branch calls the matching `box_*` function.

- `box(v)` returns **+1** just like the underlying `box_*` function, and evaluates `v` exactly once
  (the `_Generic` controlling expression is not evaluated). Top-level `const` on scalars is ignored.
  Note that `NULL` itself is either integer `0` (boxes to `Number(0)`) or `((void *)0)` (boxes to
  `Pointer(0x0)`) depending on the platform definition — use `nil` or `null_object()` when object
  emptiness is meant.
- `unbox_as(T, obj)` selects the `unbox_*` function returning `T` and evaluates `obj` once. It
  **aborts** via `oop_fatal` on `nil` or a non-`Number` (or non-`Pointer` for `void *`), just like the
  underlying function, using the conversion rules above.
- Strings are deliberately excluded from `box` and `unbox_as`: string construction copies
  (`string_from_cstr` / `string_from_bytes`, returning a new **+1** `String`) while `string_cstr`
  borrows the internal NUL-terminated buffer (invalidated on mutation or deallocation), so strings
  do not have a symmetric `box_*`/`unbox_*` value pair. Use those string entry points directly.
- Unsupported types (`char`/`signed char`/`unsigned char`, `long double`, `char *`, `id`, typed
  pointers such as `int *`, etc.) **fail to compile** with no matching generic association rather
  than being guessed. Cast explicitly (e.g. `(int)c` for `char`) or call `box_int` / `box_ptr` directly.

## `Pointer`

`Pointer` is a concrete `Value` subclass wrapping a single `void *` value. Construct and read with
C functions only (there are no `Pointer`-specific selectors for reading the pointer):

- `box_ptr(void *p)` returns a new `Pointer` (**+1**). `box_ptr(NULL)` is a valid non-`nil` `Pointer`
  object — distinct from `nil` (the null object handle).
- `unbox_ptr(id p)` returns the stored `void *` and **aborts** on `nil` or non-`Pointer`.

`Pointer` methods:

| Selector (`-`) | Parameters | Return value & ownership | Behavior |
|---|---|---|---|
| `isEqual:` | `args[0]`: Pointer | Autoreleased `Number` bool (**+0**) | True iff `args[0]` is a `Pointer` with the same wrapped address (`NULL == NULL` is true). Non-Pointer or `nil` returns false. Requires active pool. |
| `hash` | none | Autoreleased `Number` (**+0**) | Mixed hash of the wrapped address. Requires active pool. |
| `description` | none | Autoreleased `String` (**+0**) | Hexadecimal address string such as `0x7ff...` (or `0x0` for `NULL`). Requires active pool. |
| `copy` | none | `self` after `retain` (**+1**) | Returns the same `Pointer` with one extra retain. |

## `Null`

`Null` subclasses `Object` directly and is marked **INTERNAL**: `send(Null, sel("alloc"))` aborts, and
`Null` cannot be subclassed. There is exactly one instance for the lifetime of the process — the
immortal singleton returned by null_object() or by class method `+null`:

- C: `id n = null_object();` (**+0**, no retain/release needed).
- Selector: `id n = send(Null, sel("null"));` (`+null`, **+0**, returns the same singleton).

Purpose: represent emptiness inside `Array` and `Dictionary`, which forbid `nil` elements/keys/values.
`Null` itself can still be messaged (`isEqual:`, `description`, etc.) and is immortal, so `retain`,
`release`, and `autorelease` on it never change memory lifetime.

| Selector | Parameters | Return value & ownership | Behavior |
|---|---|---|---|
| `+null` | none | Immortal `Null` singleton (**+0**) | Same object as `null_object()`. |
| `-isEqual:` | `args[0]`: any or `nil` | Autoreleased `Number` bool (**+0**) | True iff `args[0]` is the `Null` singleton (`args[0] == self`). Requires active pool. |
| `-hash` | none | Autoreleased constant `Number` (**+0**) | Fixed constant hash. Requires active pool. |
| `-description` | none | Autoreleased `String` (`"<Null>"`) (**+0**) | Requires active pool. |
| `-copy` | none | `self` (**+1** family, but immortal no-op) | Returns `self` directly without retain; `copy` returns on immortal objects do not need release. |

Other `Null` behavior comes from `Object`: `retain`/`release` are no-ops, `dealloc` sent manually aborts.
