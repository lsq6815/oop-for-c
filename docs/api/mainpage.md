@mainpage OOP for C

OOP for C is a small, single-threaded Objective-C-style object-oriented runtime written in pure
ISO C11. User classes are built dynamically through the runtime — applications never hand-write
object struct layouts or vtables. All built-in value types and containers (String, Number, Pointer,
Null, Array, Dictionary) ship with the library and are reached through the same message-sending
machinery as user classes.

## Where to look

The documentation has two complementary parts:

- **C Runtime API** (generated from the domain headers `include/oop/oop_*.h`, all re-exported by the
  `<oop/oop.h>` umbrella header): function prototypes, types, macros, class globals, parameter rules,
  and ownership contracts. Start at the module list:
  - @ref handles_types
  - @ref builtin_classes
  - @ref runtime_queries
  - @ref selectors
  - @ref methods
  - @ref properties
  - @ref messaging
  - @ref boxing
  - @ref value_entry
- **Built-in Class and Selector Reference** (hand-maintained Markdown pages): methods invoked via
  `send(obj, sel("..."), ...)`. Doxygen cannot see selectors as C functions, so their signatures,
  selector strings, argument types, and +1/+0 ownership live on these pages:
  - @ref api_memory_rules — MRC ownership, autorelease pools, weak references, immortality, and
    the fail-fast error model. **Read this first before writing non-trivial code.**
  - @ref api_base_classes — `Object` / `ObjectMeta` class and instance methods, `AutoreleasePool`,
    and the internal `Selector` / `Method` / `Property` descriptor classes.
  - @ref api_value_types — `Value` abstract contract, `Number`, `Pointer`, `Null`, and numeric
    conversion rules.
  - @ref api_string — mutable byte `String` methods and C entry points.
  - @ref api_array — mutable ordered `Array` methods and reentrancy guarantees.
  - @ref api_dictionary — mutable `Dictionary` methods, key contracts, and callback mutation guard.
  - @ref api_sugar — optional macro syntax sugar in `<oop_sugar/oop_sugar.h>` (standalone header,
    lowercase common wrappers, uppercase built-in mappings, and paired pool macros).

## Design highlights

- **Pure C11, standard library only**: compiled with extensions off and `-Wall -Wextra -Wpedantic -Werror`.
  No GNU extensions, no platform APIs, no third-party runtime dependencies.
- **Runtime-built user classes**: declare fields with class_addProperty() before finalization,
  install IMPs with class_addMethod() / class_addClassMethod(), and finalize with class_finalize().
- **Uniform IMP signature**: every method is an `IMP` receiving `(self, cmd, args, argc)`. Return
  objects (`id`) only; return `nil` when there is no meaningful result.
- **Objects across `send` only**: primitive C values cross into messages only through explicit
  boxing (`box_int()`, `string_from_cstr()`, etc.) and unboxing (`unbox_int()`, `string_cstr()`, ...).
- **Manual Reference Counting (MRC)**: `retain` / `release` / `autorelease` with scoped
  `AutoreleasePool` instances, zeroing `weak` properties, and immortal runtime metadata objects.
- **Single-threaded and fail-fast**: reference counts are plain integers with no locks or atomics.
  Contract violations print `oop: ...` to `stderr` and call `abort()`.

## Minimal example

Every non-trivial program should wrap work that produces autoreleased (`+0`) objects in an active
`AutoreleasePool` and end it with `drain`:

```c
#include <oop/oop.h>

static id Person_greet(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd;
    (void)args;
    (void)argc;
    id name = send(self, sel("name"));            /* +0 borrowed getter result */
    id greeting = string_from_cstr("Hello, ");    /* +1, owned by us */
    send(greeting, sel("appendString:"), name);
    send(greeting, sel("autorelease"));           /* hand our +1 to the pool (+0) */
    return greeting;
}

int main(void) {
    oop_runtime_init();
    id pool = send(AutoreleasePool, sel("new"));   /* pushes pool onto pool stack */

    Class Person = class_create("Person", Object);
    class_addProperty(Person, "name", OOP_PROP_STRONG);
    class_addMethod(Person, sel("greet"), Person_greet, OOP_OWNERSHIP_AUTO);
    class_finalize(Person);

    id p = send(Person, sel("new"));               /* alloc + init, +1 */
    id alice = string_from_cstr("Alice");          /* +1 */
    send(p, sel("setName:"), alice);               /* setter retains its own copy */
    send(alice, sel("release"));                  /* release our own +1 */

    id msg = send(p, sel("greet"));                /* +0, lives in pool */
    (void)msg;                                    /* string_cstr(msg) is "Hello, Alice" */

    send(p, sel("release"));                      /* release our +1 on p */
    send(pool, sel("drain"));                     /* releases pool objects, destroys pool */
    return 0;
}
```

For a complete end-to-end walkthrough (properties, weak references, `sendSuper`, boxing,
collections, and MRC), see the mirrored example pair in the repository:
`examples/person_core_demo.c` (pure `<oop/oop.h>`, CMake target `oop_demo_core`) and
`examples/person_sugar_demo.c` (using the optional `<oop_sugar/oop_sugar.h>` sugar macros,
CMake target `oop_demo_sugar`).

## Building the documentation locally

From the repository root, with Doxygen (and optionally Graphviz for diagrams) installed:

```sh
python scripts/quality.py docs
# or via CMake target (when Doxygen was found at configure time):
cmake --build build --target docs
```

The HTML site is generated into `build/docs/html/` (`index.html` is the entry page). Warnings are
treated as errors (`WARN_AS_ERROR = YES`), so undocumented public symbols or broken cross-references
fail the build.
