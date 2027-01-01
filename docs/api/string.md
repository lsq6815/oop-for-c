@page api_string String

`String` is a **mutable byte string** class inheriting directly from `Object`. It stores raw bytes
(`UTF-8` is passed through uninterpreted — `length` and indices count **bytes**, not Unicode code
points), permits embedded `'\0'` bytes inside the string, and maintains an extra trailing `'\0'`
sentinel at `bytes[length]` at all times.

## Constructing and inspecting strings

Three ways to create a `String` (all return **+1** owned objects):

```c
id a = string_from_cstr("hello");             /* +1, copies strlen bytes */
id b = string_from_bytes("a\0b", 3);          /* +1, embedded NUL supported */
id c = send(String, sel("new"));              /* +1, starts as empty string "" */
```

`string_from_cstr(NULL)` aborts. `string_from_bytes(NULL, 0)` is valid and produces an empty string,
whereas `string_from_bytes(NULL, n)` with `n > 0` aborts.

To read bytes from C without a selector, use `const char *p = string_cstr(s);` (in @ref value_entry):
returns a **borrowed** pointer to the internal NUL-terminated buffer. That pointer becomes invalid as
soon as `s` is mutated by `appendString:` or deallocated — never `free` it, and if you mutate `s` later
re-fetch `string_cstr(s)`. Passing `nil` or a non-`String` to `string_cstr` aborts.

Remember that `String` also needs an active `AutoreleasePool` if you autorelease it or call methods
that return autoreleased temporaries (such as `length` or `byteAt:`).

## Index rules (`byteAt:`)

Index parameters are `Number` objects converted by the runtime's index helper. The conversion
**aborts** when:

- `args[0]` is `nil` or not a `Number`.
- The number is negative (signed `< 0`, or double `< 0`).
- The number is a fractional double (for example `1.5` — indices must be exact integers), `NaN`, or
  infinite.
- The resulting value does not fit in `size_t` or is `>= length` (or `>= count` for containers).

Only non-negative integral `Number` values within bounds are accepted.

## `String` methods

In addition to inherited `Object` methods (`retain`, `release`, `autorelease`, `retainCount`,
`isKindOf:`, `isMemberOf:`, `respondsToSelector:`, `class`, `superclass`), `String` installs:

| Selector (`-`) | Parameters (`args`) | Return value & ownership | Behavior / abort conditions |
|---|---|---|---|
| `init` | none | `self` (**+0**) | Initializes (or resets) `self` to an empty string with a valid trailing NUL buffer. |
| `length` | none | Autoreleased `Number` byte count (`unsigned long long`) (**+0**) | Number of bytes excluding the trailing NUL. Requires active pool. |
| `byteAt:` | `args[0]`: Number index | Autoreleased `Number` integer in `0..255` (**+0**) | Returns the unsigned byte value at that offset. Aborts on invalid/non-integral/negative index or `index >= length`. Requires active pool. |
| `appendString:` | `args[0]`: String | `nil` | Appends `args[0]`'s bytes to the end of `self`. **Self-append is supported** (`send(s, sel("appendString:"), s)` duplicates its contents safely). Aborts if argument is `nil` or not a `String`. |
| `isEqual:` | `args[0]`: String or `nil` | Autoreleased `Number` bool (**+0**) | True iff both are `String`s with identical byte lengths and `memcmp`-equal contents. Returns false for `nil` or non-`String` objects. Requires active pool. |
| `hash` | none | Autoreleased `Number` (`unsigned long long`) (**+0**) | FNV-1a 64-bit hash over the raw bytes (equal byte sequences have equal hashes). Requires active pool. |
| `description` | none | `self` (**+0**, borrowed, **not** autoreleased or copied) | Returns the receiver itself; does not allocate a new string. |
| `copy` | none | Independent new `String` (**+1**) | Mutable byte-for-byte copy. Mutating the copy with `appendString:` never affects the original. |
| `dealloc` | none | `nil` | Frees the byte buffer and chains via `sendSuper` to `Object -dealloc`. |

## Usage example

```c
id pool = send(AutoreleasePool, sel("new"));
id path = string_from_cstr("/usr/local");            /* +1 */
id file = string_from_cstr("/bin/app");              /* +1 */

send(path, sel("appendString:"), file);              /* path is now "/usr/local/bin/app" */
send(file, sel("release"));                          /* release our +1 on file */

size_t len = (size_t)unbox_ullong(send(path, sel("length"))); /* len == 18 */
id idx = box_int(0);                                  /* +1, index argument */
id firstByte = send(path, sel("byteAt:"), idx);       /* firstByte is +0 (value 47, '/'), pool owns */
send(idx, sel("release"));                            /* release index's +1 */
(void)len;
(void)firstByte;

id pathCopy = send(path, sel("copy"));               /* +1 independent copy */
send(path, sel("appendString:"), path);              /* self-append -> length doubles */
(void)pathCopy;

send(pathCopy, sel("release"));                      /* release copy's +1 */
send(path, sel("release"));                          /* release path's +1 */
send(pool, sel("drain"));
```
