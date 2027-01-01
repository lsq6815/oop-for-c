@page api_dictionary Dictionary

`Dictionary` is a **mutable** hash map inheriting directly from `Object`, mapping **copied keys** to
**retained values**. It is mutable-only (no immutable `NSDictionary` counterpart in this version).

## Key and value contracts

- **Neither keys nor values may be `nil`** in `setObject:forKey:`. To store emptiness as a value, store
  the immortal `Null` singleton (`null_object()`). Because stored values can never be `nil`,
  `objectForKey:` returning `nil` unambiguously means "key not found" (it also returns `nil` when
  passed `nil` as the key).
- **Keys are copied on insertion** via `send(key, sel("copy"))`. A new key is retained by its `copy`
  result (+1 handed to the dictionary's slot). Mutating the original object after insertion (for
  example appending to a mutable `String` key) does **not** affect the stored key or break future
  lookups with an equivalent fresh key. When a key already exists (matched by hash + `isEqual:`),
  the **existing stored key object is kept** and the newly produced key copy is discarded.
- **Values are retained** on insertion and released on replacement, removal, clearing, or dictionary
  deallocation. Passing a +1 value does not consume your +1 — release it yourself afterwards.
- **Key behavior requirements**: any object used as a key must implement:
  - `hash` returning a `Number` (unboxed with `unbox_ullong()`).
  - `isEqual:` returning a `Number` boolean (unboxed with `unbox_bool()`). Keys matching by equality
    **must** have identical `hash` values (standard hash table invariant).
  - `copy` returning a non-`nil` independent or self-retained object (+1).
  Built-in `String` and `Number` keys work out of the box.

Construct with `send(send(Dictionary, sel("alloc")), sel("init"))` or `send(Dictionary, sel("new"))`
(both **+1**).

## `Dictionary` methods

`Dictionary` inherits standard `Object` methods and installs these 12 instance methods.
All `Number`-returning queries and `allKeys` return **autoreleased (+0)** objects and require an active
`AutoreleasePool`.

| Selector (`-`) | Parameters (`args`) | Return value & ownership | Behavior / abort conditions |
|---|---|---|---|
| `init` | none | `self` (**+0**) | Initializes a fresh empty hash table (also clears any prior contents if re-sent). |
| `count` | none | Autoreleased `Number` entry count (**+0**) | Number of key-value pairs. Requires active pool. |
| `objectForKey:` | `args[0]`: key or `nil` | Value for key (**+0**, borrowed), or `nil` if absent / key is `nil` | Retains `self` and key during hashing/probing. Returns borrowed value; `retain` it if needed beyond subsequent mutations. |
| `setObject:forKey:` | **`args[0]` = value, `args[1]` = key** (note value-first order!) | `nil` | If key absent: copies key (`copy` +1), retains value, inserts entry. If key already present (`isEqual:`): retains new value, updates slot, releases old value (setting the exact same object twice is safe) and keeps the existing key. Aborts on `nil` value or `nil` key, or if `copy` returns `nil`. |
| `removeObjectForKey:` | `args[0]`: key or `nil` | `nil` | `nil` key is a no-op. Otherwise finds key via `hash`/`isEqual:`, removes slot, bumps version, and releases both stored key and value. |
| `removeAllObjects` | none | `nil` | Detaches internal table and clears count first, then releases all keys and values. Holds temporary retain on `self` so reentrant `dealloc` callbacks see an empty dictionary safely. |
| `allKeys` | none | Autoreleased new `Array` of all keys (**+0**) | Order is unspecified (hash table order). Array retains the keys. Requires active pool. |
| `isEqual:` | `args[0]`: Dictionary (or other / `nil`) | Autoreleased `Number` bool (**+0**) | True iff same count and for every key in `self` there is a matching key in `args[0]` whose value is `isEqual:` to `self`'s value. Runs against retained snapshots of both tables. Requires active pool. |
| `hash` | none | Autoreleased `Number` (**+0**) | Order-independent symmetric combination of entry key/value hashes (so two equal dictionaries hash equally regardless of insertion order). Runs on a retained snapshot. Requires active pool. |
| `description` | none | Autoreleased `String` (**+0**) | Builds a String starting with `{ ` and then `keyDesc = valueDesc; ` per entry followed by `}` (via `description` on each key and value — key/value `description` must return a `String`). Runs on a retained snapshot. Requires active pool. |
| `copy` | none | New independent `Dictionary` (**+1**) | Shallow dictionary copy: new independent table; keys are re-inserted via `copy` and values are retained. Snapshot-safe. |
| `dealloc` | none | `nil` | Detaches table, releases all keys and values, frees table storage, and chains via `sendSuper` to `Object -dealloc`. |

## Callback mutation safety (hard fail-fast guard)

Lookup and mutation operations (`objectForKey:`, `setObject:forKey:`, `removeObjectForKey:`) invoke
**user-provided `hash`, `isEqual:`, and `copy` implementations** on keys. A key's callback might try to
mutate the very `Dictionary` being queried, which could reallocate or rehash the table underneath the
active lookup.

`Dictionary` protects against this:

- Before each key callback it temporarily retains `self` and `key` (and existing candidate keys
  during probing) and records the table's internal `version` counter.
- If `version` changes after the `hash` or `isEqual:` callback returns (or after `copy` during a new
  key insertion), the runtime **immediately aborts** with
  `oop: dictionary mutated during key callback`. It never resumes probing with stale bucket pointers
  or indices.
- Structural operations on the dictionary itself (`version` bumps on insert, replacement, removal,
  clear, and rebuild/resize) are what trigger this detection. Note: mutating *some other* unrelated
  dictionary in a callback is harmless; mutating the *same* dictionary during its own key callbacks
  is a contract violation.

By contrast, `isEqual:`, `hash`, `description`, and `copy` take **retained snapshots** of all entries
before invoking callbacks, so user code running in value `isEqual:`/`hash`/`description` or in
`setObject:forKey:`-free paths cannot corrupt live table storage.

## Usage example (correct ownership and value-first argument order)

```c
id pool = send(AutoreleasePool, sel("new"));
id dict = send(Dictionary, sel("new"));              /* +1 */
id key = string_from_cstr("lang");                   /* +1 */
id val = string_from_cstr("C");                      /* +1 */

send(dict, sel("setObject:forKey:"), val, key);      /* args[0]=value, args[1]=key */
send(val, sel("release"));                           /* dict retains its own value */
send(key, sel("release"));                           /* dict copied its own key */

id lookupKey = string_from_cstr("lang");
id found = send(dict, sel("objectForKey:"), lookupKey); /* +0 borrowed value */
send(lookupKey, sel("release"));
(void)found;                                         /* string_cstr(found) is "C" */

id nullValue = null_object();                        /* Null singleton +0 */
send(dict, sel("setObject:forKey:"), nullValue, key); /* valid: Null is a real non-nil object */

send(dict, sel("release"));                          /* releases remaining keys and values */
send(pool, sel("drain"));
```
