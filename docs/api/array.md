@page api_array Array

`Array` is a **mutable, ordered** collection of object handles inheriting directly from `Object`.
`Array` is mutable-only (there is no separate immutable `NSArray` counterpart in this version).

## Element ownership and rules

- `Array` **retains** every element on insertion (`addObject:`, `replaceObjectAtIndex:withObject:`,
  and inside `copy`) and **releases** elements on replacement, removal, clearing, and deallocation.
- **Elements must never be `nil`.** Passing `nil` to an insertion method aborts. Use the `Null`
  singleton (`null_object()`) to represent an explicit empty value.
- Passing a +1 object to an `Array` mutator does not transfer your +1: the array retains its own
  reference, and you must still release your own +1 (see @ref api_memory_rules).
- `objectAtIndex:` returns a **borrowed (+0)** element handle. If you store it beyond a mutation that
  might remove it from the array (or beyond a pool drain), `retain` it first.

Construct with `send(send(Array, sel("alloc")), sel("init"))` or `send(Array, sel("new"))` (both +1).

## Index rules

All index parameters must be non-`nil` `Number` objects holding an exact non-negative integer that
fits in `size_t` and is `< count`. Negative numbers, fractional doubles, `NaN`, non-`Number` objects,
and indices `>= count` all abort via `oop_fatal`.

## `Array` methods

`Array` inherits the standard `Object` methods and installs the following 13 instance methods.
All `Number`-returning queries are **autoreleased (+0)** and require an active `AutoreleasePool`.

| Selector (`-`) | Parameters (`args`) | Return value & ownership | Behavior / abort conditions |
|---|---|---|---|
| `init` | none | `self` (**+0**) | Initializes an empty array and returns `self`. |
| `count` | none | Autoreleased `Number` (`unsigned long long`) (**+0**) | Number of elements currently stored. Requires active pool. |
| `objectAtIndex:` | `args[0]`: Number index | Element at index (**+0**, borrowed) | Aborts on invalid index or `index >= count`. |
| `addObject:` | `args[0]`: non-`nil` object | `nil` | Retains `args[0]` and appends to the end. Aborts if `args[0]` is `nil`. |
| `replaceObjectAtIndex:withObject:` | `args[0]`: Number index; `args[1]`: new object | `nil` | Retains new object first, swaps the slot, then releases old object (safe if replacing with the identical pointer). Aborts on out-of-range index or `nil` replacement. |
| `removeObjectAtIndex:` | `args[0]`: Number index | `nil` | Removes element, shifts subsequent elements one position left, then releases the removed element. Aborts on out-of-range index. |
| `removeAllObjects` | none | `nil` | Clears the array and releases all elements. Detaches internal storage and retains `self` before releasing elements so element `dealloc` callbacks reentering the array see an empty container safely. |
| `containsObject:` | `args[0]`: non-`nil` object | Autoreleased `Number` bool (**+0**) | Calls `isEqual:` on candidate elements comparing against `args[0]` (unboxed via `unbox_bool()`, so element `isEqual:` implementations should return a `Number`). Aborts if `args[0]` is `nil`. Requires active pool. |
| `isEqual:` | `args[0]`: Array (or other / `nil`) | Autoreleased `Number` bool (**+0**) | True iff `args[0]` is an `Array` with the same count and element-wise `isEqual:` returns true for every position. Comparing `self` with `self` returns true without iterating. Requires active pool. |
| `hash` | none | Autoreleased `Number` (**+0**) | Order-dependent combination of count and each element's `hash` (elements' `hash` must return a `Number`, read with `unbox_ullong()`). Requires active pool. |
| `description` | none | Autoreleased `String` (**+0**) | Builds a fresh String like `[elem1desc, elem2desc]` by sending `description` to each element and appending the resulting `String` (elements' `description` must return a `String`; empty array yields `[]`). Requires active pool. |
| `copy` | none | New independent `Array` (**+1**) | Shallow copy: a new array containing the same element objects, each retained once by the new array. |
| `dealloc` | none | `nil` | Detaches element buffer, releases all elements, frees buffer, and chains via `sendSuper` to `Object -dealloc`. |

## Reentrancy and callback safety

Some built-in methods invoke **user code callbacks** on elements: `isEqual:` (during `isEqual:` and
`containsObject:`), `hash` (during `hash`), and `description` (during `description`). `Array` is
designed so those callbacks can safely message or even mutate containers (including the original
array) without causing use-after-free or iterator invalidation:

- `containsObject:`, `isEqual:`, `hash`, and `description` first take a **snapshot** of the elements
  with temporary retains (`oop_retain_raw`) and temporarily retain `self` (and `target`/`other` where
  applicable). Every callback runs against the snapshot, never re-reading `self`'s internal array
  pointer or count across callbacks. Snapshots are released item by item after all callbacks finish.
- Mutators (`replaceObjectAtIndex:withObject:`, `removeObjectAtIndex:`, `removeAllObjects`) finish
  updating their internal slot/count/buffer **before** releasing the displaced old objects, so a
  `dealloc` callback reentering the container observes a consistent state.
- Note that if an `isEqual:` callback mutates the array, `containsObject:` / `isEqual:` compare against
  the pre-call snapshot semantics, and any objects returned from element `isEqual:` are treated as
  autoreleased booleans (`unbox_bool` immediately reads them — avoid custom `isEqual:` overrides that
  return non-`Number` objects).

## Usage example

```c
id pool = send(AutoreleasePool, sel("new"));
id arr = send(Array, sel("new"));                    /* +1 */
id s1 = string_from_cstr("alpha");                   /* +1 */
id s2 = string_from_cstr("beta");                    /* +1 */

send(arr, sel("addObject:"), s1);
send(arr, sel("addObject:"), s2);
send(s1, sel("release"));                            /* arr holds its own retains now */
send(s2, sel("release"));

id idx = box_int(1);                                  /* +1 Number index */
id item1 = send(arr, sel("objectAtIndex:"), idx);     /* +0 borrowed element ("beta") */
(void)item1;

id idx0 = box_int(0);                                 /* +1 Number index 0 */
send(arr, sel("replaceObjectAtIndex:withObject:"), idx0, item1); /* replaces "alpha" with "beta" */
send(idx0, sel("release"));
send(idx, sel("release"));

send(arr, sel("release"));                            /* releases arr and its element retains */
send(pool, sel("drain"));                             /* drains pool and destroys pool */
```

