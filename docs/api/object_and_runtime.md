@page api_base_classes Object, AutoreleasePool, and Descriptor Classes

## Class and metaclass layout

Every user class `C` created with class_create() has a paired metaclass `M(C)` (named `"<name>Meta"`):

- `C`'s `isa` is `M(C)`; `C`'s `superclass` is the class passed to class_create().
- `M(C)`'s `superclass` is the metaclass of `C`'s superclass, except for root metaclasses whose
  superclass is `Object` (the standard Objective-C metaclass chain layout).
- Instance methods added with class_addMethod(C, ...) are stored in `C`'s own method table and are
  inherited by subclasses. Class methods added with class_addClassMethod(C, ...) are installed on
  `M(C)` and inherited by subclasses' class objects through the metaclass superclass chain.

All class objects, metaclasses, selectors, methods, and properties are immortal (see
@ref api_memory_rules). Selector metadata and method metadata are queried via the C API:
@ref selectors, @ref methods, and @ref properties.

## `Object` and `ObjectMeta` methods

All built-in classes inherit from `Object` directly or indirectly. Methods below returning a boolean
return an **autoreleased `Number`** (`1` or `0`) — they require an active `AutoreleasePool` and must
never be `release`d by the caller. Unbox them with `unbox_bool()` when calling in C.

### Class methods (installed on `ObjectMeta`, inherited by all metaclasses)

| Selector (`+`) | Parameters (`args`) | Return value & ownership | Notes / abort conditions |
|---|---|---|---|
| `alloc` | none (`argc == 0`) | New instance of the receiver class, reference count 1 (**+1**) | Aborts on metaclass, `Value` (ABSTRACT), or INTERNAL classes. Auto-finalizes the class if unfinalized. Field slots start zeroed (`nil`). |
| `new` | none | `[[self alloc] init]` (**+1**) | Returns result of `init` on the freshly allocated instance. |
| `class` | none | Receiver class object itself (**+0**) | Sent to a class object returns that class. |
| `superclass` | none | Superclass of receiver class (**+0**) | For `send(Object, sel("superclass"))` returns `nil`. |

### Instance methods (installed on `Object`, inherited by all instances)

| Selector (`-`) | Parameters (`args`) | Return value & ownership | Notes / abort conditions |
|---|---|---|---|
| `init` | none | `self` (**+0**) | Base implementation performs no work and returns `self`. Subclasses overriding `init` should call `super` and return the resulting object. |
| `dealloc` | none | `nil` (**+0**) | Cleans Property slots, frees instance memory. Aborts on immortal objects. Normally invoked automatically at refcount 0; user overrides must chain via sendSuper(). Never call `dealloc` manually on a live object you still own. |
| `retain` | none | `self` (**+0**, refcount incremented) | No-op on immortal objects. Aborts if refcount is already 0. |
| `release` | none | `nil` | Decrements refcount; at 0 runs the destruction sequence and deallocates. No-op on immortal objects. Aborts on over-release (refcount already 0). |
| `autorelease` | none | `self` (**+0**) | Registers `self` with the innermost active pool without changing refcount now. Aborts if no pool is active (except on `nil` / immortal objects, which are no-ops). |
| `retainCount` | none | Boxed `Number` with current strong refcount, autoreleased (**+0**) | Immortal objects report `ULLONG_MAX`. Requires active pool. |
| `class` | none | `object_getClass(self)` (**+0**) | The dynamic class of `self`. |
| `superclass` | none | Superclass of `object_getClass(self)` (**+0**) | `nil` for direct `Object` instances. |
| `isKindOf:` | `args[0]`: Class | Autoreleased `Number` bool (**+0**) | True if `self`'s class chain contains `args[0]`. `nil` argument returns false; non-`nil` non-Class argument aborts. Requires active pool. |
| `isMemberOf:` | `args[0]`: Class | Autoreleased `Number` bool (**+0**) | True only if `object_getClass(self) == args[0]`. `nil` returns false; non-Class non-`nil` aborts. Requires active pool. |
| `respondsToSelector:` | `args[0]`: `SEL` | Autoreleased `Number` bool (**+0**) | Looks up selector along `self`'s class chain. Aborts if `args[0]` is `nil` or not a Selector object. Requires active pool. |
| `isEqual:` | `args[0]`: any object or `nil` | Autoreleased `Number` bool (**+0**) | Default is pointer identity (`self == args[0]`). Built-in value/container subclasses override this. Requires active pool. |
| `hash` | none | Autoreleased `Number` (`unsigned long long`) (**+0**) | Default mixes the object address. Equal objects must have equal hashes (important for Dictionary keys). Requires active pool. |
| `description` | none | Autoreleased `String` (`"<ClassName: 0xaddress>"`) (**+0**) | Format is `<` + class name + `: 0x` + lowercase hex address + `>` (without the outer quotes). Allocates buffer dynamically, so arbitrarily long class names work. Requires active pool. |
| `copy` | none | Aborts by default | Root default raises `copy not supported by class ...` via `oop_fatal`. Subclasses that support copying must override it and return an independent +1 object (or retained immutable self). |

### Overriding `-dealloc` and calling `super`

In an IMP override, always pass `cmd` through to sendSuper() and never touch property memory with
hand-computed offsets (use getters/setters or `property_getOffset()` after finalization):

```c
static id Sub_dealloc(id self, Method cmd, const id *args, size_t argc) {
    (void)args;
    (void)argc;
    /* Clean up any non-Property C resources owned by this subclass here. */
    return sendSuper(self, cmd, sel("dealloc"));
}
```

If a user `-dealloc` omits the `sendSuper` chain to `Object`, instance memory and field cleanup will
leak — matching classic MRC responsibility.

## `AutoreleasePool` methods

Inherits `new`/`alloc`/`class`/`superclass` class methods. Overrides instance `init` and the MRC trio.
`AutoreleasePool` is a normal (non-INTERNAL, non-abstract) built-in class so `alloc` works, but its
instances may only be managed by `init` and `drain`. Full stack and drain semantics are specified in
@ref api_memory_rules.

| Selector (`-`) | Parameters | Return value | Notes / abort conditions |
|---|---|---|---|
| `init` | none | `self` (**+0**) | Pushes pool onto the active pool stack. Aborts if this pool is already active. |
| `drain` | none | `nil` | Must be called on the active top-of-stack pool. Pops it, releases pooled objects in insertion order, frees its buffer, and releases the pool's own initial +1 (destroying the pool). |
| `retain` | none | Aborts | Pools cannot be retained. |
| `release` | none | Aborts | End pool lifetime exclusively via `drain`. |
| `autorelease` | none | Aborts | Pools cannot be autoreleased. |
| `dealloc` | none | `nil` | Aborts if pool is still active (`deallocated before drain` — indicates severe lifecycle misuse). |

## `Selector`, `Method`, and `Property` descriptor classes

Globals `SelectorClass`, `MethodClass`, and `PropertyClass` inherit from `Object` and are marked
**INTERNAL** and **FINALIZED**:

- They cannot be instantiated with `alloc` (aborts), and cannot be subclassed with class_create().
- Their instances are created internally by `sel_registerName()`, method registration, and
  `class_addProperty()`. Every instance is **immortal** (`retain`/`release` no-ops, `dealloc` aborts).
- They do not add extra instance selectors beyond `Object`'s defaults (`isEqual:` is pointer
  identity — which for interned `SEL` and unique `Method`/`Property` handles is also value identity).
  All introspection goes through the C functions in @ref selectors, @ref methods, and @ref properties.
