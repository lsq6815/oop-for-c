# OOP for C

A pure-C, pure-runtime object system built as a learning project. Everything about the object model — classes, metaclasses, methods, fields/properties, message dispatch, and manual reference counting — is constructed and operated at runtime in ISO C11. User code never writes structs or vtables to define a class; classes are assembled through runtime primitives.

中文文档见 [README_zh.md](README_zh.md)。

## Features

- **Self-consistent object model.** Every object has a class; every class is an object and an instance of its metaclass. The full `isa` / `superclass` graph is present (`Object` → `ObjectMeta`, metaclass chains, root metaclass whose superclass is the root class), with instance methods, class methods and `sendSuper`.
- **Runtime-built classes.** `class_create`, `class_addProperty`, `class_addMethod`, `class_addClassMethod`, `class_replaceMethod` and `class_finalize`. A class is finalized before instantiation: its instance size and property offsets are computed, and abstract-class requirements are checked. Fields can only be added before finalization; methods can be added or replaced at any time and take effect immediately.
- **Methods and fields are runtime objects.** `Selector`, `Method` and `Property` are objects with their own classes. A `Property` *is* the field: it holds the attributes, storage offset, and the generated getter/setter `Method` objects. There is no separate ivar object and no direct field access; getters and setters are ordinary methods invoked through `send`.
- **One messaging entry point.** `send(receiver, selector, ...)` accepts and returns objects only. Primitive C values are boxed and unboxed with `box_*` / `unbox_*` (Number), `box_ptr` / `unbox_ptr` (Pointer), and `string_from_*` (String), or, for those 12 numeric/`void *` types, via the pure C11 `_Generic` convenience macros `box(v)` and `unbox_as(T, obj)` (strings stay on `string_from_*` / `string_cstr`).
- **Complete manual reference counting.** `retain` / `release` / `autorelease`, `retainCount`, nested `AutoreleasePool`s, strong / weak / copy / assign property attributes, zeroing weak references, and ownership conventions for returned objects. `alloc` / `new` / `copy` / `mutableCopy` methods return +1 by default; every other method returns +0. The resolved ownership flag is stored on each `Method` object and can be overridden at registration.
- **Base library.** `Object`, `ObjectMeta`, abstract `Value`, `Number`, `Pointer`, `Null` (boxes `nil` for containers), `String`, `Array`, `Dictionary`, `AutoreleasePool`, plus the internal descriptor classes `Selector`, `Method`, `Property`.
- **Fail fast.** Invalid runtime usage prints an `oop: ...` diagnostic to `stderr` and calls `abort()`. Sending to `nil` returns `nil`; an unrecognized selector aborts.

## Quick start

Requirements: an ISO C11 compiler (tested with GCC 15.2 on Windows/MinGW), CMake 3.20+, and optionally Ninja.

```sh
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/oop_demo_core.exe    # pure-core demo; on POSIX: ./build/oop_demo_core
./build/oop_demo_sugar.exe   # sugar version; on POSIX: ./build/oop_demo_sugar
```

If Ninja is not installed, omit `-G Ninja -DCMAKE_C_COMPILER=gcc` and use your default CMake generator. All project targets compile as C11 with `-Wall -Wextra -Wpedantic -Werror` and compiler extensions disabled.

Two mirrored example programs give the same guided tour with identical behavior (same 9 sections, same runtime output apart from `0x...` addresses): **`oop_demo_core`** (`examples/person_core_demo.c`, pure `<oop/oop.h>`) and **`oop_demo_sugar`** (`examples/person_sugar_demo.c`, `<oop/oop.h>` + `<oop_sugar/oop_sugar.h>`). Both assemble an `Animal` / `Person` hierarchy at runtime and demonstrate strong/weak/copy properties, `sendSuper`, class methods and metaclasses, weak references becoming `nil`, boxing, containers, nested autorelease pools, and deallocation order. The sugar version uses sugar macros where they exist and deliberately keeps raw `send`/runtime APIs where sugar has no wrapper, so diffing the two files shows exactly what sugar covers:

```sh
git diff --no-index examples/person_core_demo.c examples/person_sugar_demo.c
```

## Pretty runners

The C executables deliberately stay pure C11 with no platform APIs, so they emit plain text. The bundled runner scripts configure, build and run them with `--machine` (a stable tab-separated protocol), parse the output and re-render it with ANSI colors and bold styling:

```sh
./scripts/run.sh test          # Bash: Debug build + formatted oop_tests
./scripts/run.sh bench         # Bash: Release build + formatted oop_bench
```

```powershell
powershell -File scripts/run.ps1 test
powershell -File scripts/run.ps1 bench
```

Both scripts accept `--no-color` / `-NoColor` (and `--color` / `-Color` to force colors); colors also turn off automatically when output is redirected or `NO_COLOR` is set. Benchmark timings automatically switch between `ns`, `us`, `ms` and `s`, with a distinct color per unit (cyan, green, yellow, magenta). The scripts return the underlying test/benchmark exit code. Without `--machine`, `oop_tests` and `oop_bench` keep their plain human-readable output, and CTest continues to use that mode.

## Code quality and Git hooks

The repository enforces a single quality toolchain (scripts use the Python standard library only; the C library itself has no Python dependency).

Prerequisites:
- Python 3 and `pre-commit` (`python -m pip install pre-commit`).
- LLVM 23 (`clang-format` and `clang-tidy`). On Windows you can install the MinGW-native build via Scoop: `scoop install mingw-mstorsjo-llvm-ucrt`. **Reopen the terminal after installing LLVM** to refresh `PATH`; alternatively point the `CLANG_FORMAT` / `CLANG_TIDY` environment variables at the binaries or command names.

Install the local Git hooks once (installs both `pre-commit` and `pre-push`; all hooks are `repo: local` so no external hook repositories are cloned):

```sh
pre-commit install
```

- On `git commit` (fast checks on changed files, typically a few seconds; never rewrites files): `clang-format` check on changed `.c/.h` files, project contract lint, and trailing-whitespace/final-newline hygiene. If formatting fails, run `python scripts/quality.py format` and re-stage.
- Before `git push` (full scope, short-circuits on the first failure): full hygiene, contract checks, format check, parallel `clang-tidy`, then a full CMake Debug build and `ctest` (`oop_tests`, `oop_sugar_tests`, `oop_demo_core` and `oop_demo_sugar`).
- `git commit --no-verify` / `git push --no-verify` bypass hooks only for emergencies; CI still runs every check.

Manual commands and CMake targets:

| Command | Purpose | CMake target |
|---|---|---|
| `python scripts/quality.py format` | Rewrite formatting on all tracked `.c/.h` | `cmake --build build --target format` |
| `python scripts/quality.py format-check` | Check formatting without editing files | `cmake --build build --target format-check` |
| `python scripts/quality.py lint` | Parallel full `clang-tidy` (warnings fail) | `cmake --build build --target lint` |
| `python scripts/quality.py contracts` | Header allowlist, boundary, extension/platform bans, test registration | `cmake --build build --target check-contracts` |
| `python scripts/quality.py pre-push` | Full pre-push gate locally | — |

The contract linter (`scripts/check_contracts.py`) checks the same rules as `AGENTS.md`: only ISO C11 headers (explicitly excluding `<threads.h>` and `<stdatomic.h>`) plus `oop/oop.h`; no `oop_internal.h` or `../` includes outside `src/`; no GNU/C23 extensions (`typeof`, `__attribute__`, `__int128`, `##__VA_ARGS__`, etc.); no platform macros such as `_WIN32` or `__linux__` in `src/` and `include/`; and every `oop_register_*_tests` module declared and called in `test_main.c`. Run the script self-tests with `python scripts/test_check_contracts.py` and `python scripts/test_quality.py`.

`.clang-tidy` exclusions and the few justified `// NOLINTNEXTLINE` comments are documented inline (keep each NOLINT line under 100 columns so clang-format never wraps it off its target line). GitHub Actions (`.github/workflows/quality.yml`) runs the LLVM 23 lint gates on pushes/PRs and runs `ctest` with Ninja + GCC on both Ubuntu and Windows.

## Benchmarks

`oop_bench` measures the runtime with a self-contained C11 harness: each case is warmed up, auto-calibrated to about 100 ms per sample, measured over three samples, and reported as median ns/op and Mops/s. Performance numbers are only meaningful in an optimized build, so use a Release configuration:

```sh
cmake -S . -B build-release -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
./build-release/oop_bench.exe    # POSIX: ./build-release/oop_bench
```

The benchmark groups are:

- **Core API**: direct C entry points for boxing/unboxing, pointer boxing and C string bridging.
- **Runtime**: `send` dispatch, property access, object lifecycle, retain/release, autorelease pools and method lookup.
- **Utility classes**: individual `String`, `Array` and `Dictionary` operations.
- **Composite scenarios**: hand-written selection sort performed on an `Array` of `Number` objects, a small `Dictionary`-backed FIFO cache, an object graph build/teardown, and repeated string concatenation.
- **Sugar comparison** (`bench/bench_sugar.c`): 4 adjacent raw-vs-sugar pairs (8 cases) measuring how sugar relates to hand-written code. The first pair (`retain+release`) uses no pool on either side, and pairs 2–3 (`array count`, `array contains`) run with identical pool-drain cadence, verifying that macro sugar matches direct `send` (plus manual `unbox`) overhead. The fourth pair intentionally contrasts `objectAtIndex:` with a **pre-boxed** `Number` index against `ARRAY_OBJECT_AT_INDEX` with a native `size_t` index (which boxes and immediately releases a temporary `Number` per call): the higher ns/op of that sugar row quantifies the **convenience of native indexing**, not slower dispatch. Core groups above stay pure `<oop/oop.h>` baselines and are never rewritten with sugar.

Every case runs a correctness check before timing. `oop_bench` is a standalone executable and is not registered with CTest.

## A tiny example

```c
#include <oop/oop.h>
#include <stdio.h>

static id Person_greet(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd; (void)args; (void)argc;
    id name = send(self, sel("name"));          /* getter: borrowed String */
    id out = string_from_cstr("Hello, ");        /* +1 owned by this method */
    id mark = string_from_cstr("!");             /* +1 */
    send(out, sel("appendString:"), name);
    send(out, sel("appendString:"), mark);
    send(mark, sel("release"));                  /* release our own +1 */
    return send(out, sel("autorelease"));        /* return +0 */
}

int main(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));

    Class Person = class_create("Person", Object);
    class_addProperty(Person, "name", OOP_PROP_STRONG); /* creates name / setName: */
    class_addMethod(Person, sel("greet"), Person_greet, OOP_OWNERSHIP_AUTO);
    class_finalize(Person);

    id p = send(Person, sel("new"));             /* +1 */
    id alice = string_from_cstr("Alice");        /* +1 */
    send(p, sel("setName:"), alice);             /* setter retains its own reference */
    send(alice, sel("release"));                 /* caller still releases its +1 */

    id msg = send(p, sel("greet"));              /* +0, autoreleased */
    printf("%s\n", string_cstr(msg));

    send(p, sel("release"));
    send(pool, sel("drain"));
    return 0;
}
```

For the complete picture see the mirrored pair [examples/person_core_demo.c](examples/person_core_demo.c) (pure core) and [examples/person_sugar_demo.c](examples/person_sugar_demo.c) (sugar).

## How classes are assembled

1. `class_create(name, superclass)` creates the class and its metaclass.
2. Before finalization, `class_addProperty(cls, name, attrs)` adds a field. It allocates a storage slot, generates a getter named `name` and a setter named `setName:`, and registers them as ordinary `Method` objects. `attrs` is exactly one of `OOP_PROP_STRONG`, `OOP_PROP_WEAK`, `OOP_PROP_COPY`, `OOP_PROP_ASSIGN`.
3. `class_addMethod` / `class_addClassMethod` / `class_replaceMethod` install methods. A method implementation always has the signature `id (*)(id self, Method cmd, const id *args, size_t argc)`.
4. `class_finalize(cls)` computes the instance layout and checks that concrete subclasses of an abstract class implement its required selectors. Calling `alloc` on an unfinalized class auto-finalizes it.

After finalization no more fields can be added, but methods can still be added or replaced and existing instances see the change immediately. There is no method cache; lookup walks the class (or metaclass) chain every time.

## Runtime rules worth knowing

- **Objects only.** `send` arguments and return values are objects (`id` or a typedef alias). Method arity comes from the selector's colon count (`setName:` takes one argument, `setObject:forKey:` takes two). Primitive values are boxed manually.
- **Ownership.** Methods whose selector's first word is exactly `alloc`, `new`, `copy` or `mutableCopy` return +1 (the caller owns a reference). All other methods return +0 (borrowed or autoreleased). `box_*`, `box(v)`, `string_from_*`, `copied` containers and `alloc`/`new` produce +1 objects. Passing a +1 object to a setter or container does not transfer that +1: the callee retains or copies for itself, and the caller still releases its own reference.
- **Autorelease pools.** Methods that create and return +0 objects (for example `isEqual:`, `hash`, `description`, `allKeys`) autorelease their result; an active `AutoreleasePool` is required. Pools nest and drain LIFO. A pool must be created with `alloc` + `init` (or `new`) and ended with `drain`, which also releases the pool itself.
- **Weak references.** `weak` is a property attribute: the setter does not retain, and the field becomes `nil` when the target is deallocated. A holder's `dealloc` unlinks its weak slots.
- **Failures.** Unrecognized selectors, invalid property/method operations, out-of-range indices, wrong argument types, over-release, and misuse of pools abort with an `oop:` diagnostic. There are no exceptions and no returning error codes.

## Optional syntax sugar

For everyday messaging, an optional header-only macro layer lives in a separate public header,
`<oop_sugar/oop_sugar.h>` (`include/oop_sugar/oop_sugar.h`). It is never included by `<oop/oop.h>`, and
it does not touch or change the core runtime in any way — every macro is a thin wrapper over `send`
(or an existing C entry point) with identical MRC semantics.

It provides 33 macros in two layers:

- **Lowercase common message sugar** (`retain`, `release`, `autorelease`, `retain_count`, `copy`,
  `description`, `hash`, `equal`, `is_kind_of`, `is_member_of`, `responds_to`, plus `null()` for the
  `Null` singleton — named `null()` instead of `NULL()` to avoid colliding with standard C `NULL`).
- **Uppercase built-in selector mappings** using exact selector words (`OBJECT_ALLOC`, `OBJECT_NEW`,
  `OBJECT_INIT`, `ARRAY_*`, `DICT_*`, `STRING_*`, plus the paired pool statements `POOL_NEW` and
  `POOL_DRAIN`).

Predicates return C `bool` and counts/lengths return C `size_t` (`hash` and `retain_count` return
`unsigned long long`). Index arguments (`ARRAY_OBJECT_AT_INDEX`, `STRING_BYTE_AT`, etc.) take native C
`size_t` values and box/unbox them internally, immediately releasing the temporary index `Number` so
nothing leaks or accumulates in the pool. For selectors with multiple arguments, parameter order
matches the selector exactly — note `DICT_SET_OBJECT_FOR_KEY(dict, value, key)` is **value first**.

```c
#include <oop/oop.h>
#include <oop_sugar/oop_sugar.h>

/* Raw messaging: */
send(arr, sel("addObject:"), item);
id elem = send(arr, sel("objectAtIndex:"), box_int(0)); /* box_int is +1: must also release it! */

/* With sugar (inside an active pool): */
ARRAY_ADD_OBJECT(arr, item);
id elem2 = ARRAY_OBJECT_AT_INDEX(arr, 0); /* native size_t index, boxed and released internally */
if (equal(elem2, item)) {                 /* C bool, no manual unbox */
    /* ... */
}

/* Dictionary value order is value first, key second (matching setObject:forKey:): */
DICT_SET_OBJECT_FOR_KEY(dict, item, key);
id found = DICT_OBJECT_FOR_KEY(dict, key); /* +0 borrowed */
(void)found;
```

Using `POOL_NEW;` / `POOL_DRAIN;` saves naming a pool variable and handles MRC ownership explicitly
(escaping results are `retain`ed or `copy`ed out before the pool drains):

```c
id make_greeting(void) {
    id result = nil;
    {
        POOL_NEW;
        id prefix = string_from_cstr("Hello, "); /* +1 */
        autorelease(prefix);                     /* pool now owns the +1 */
        id name = string_from_cstr("Ada");       /* +1 */
        autorelease(name);

        id text = copy(prefix); /* +1 independent String */
        STRING_APPEND_STRING(text, name);
        result = text; /* keep the +1 ownership; escapes safely after POOL_DRAIN */
        POOL_DRAIN;
    }
    return result; /* caller owns +1 result and releases it when done */
}
```

Three rules worth knowing before using sugar:

1. **Active pool required for non-`nil` scalar calls.** Scalar helpers (`equal`, `hash`, `ARRAY_COUNT`,
   `STRING_LENGTH`, etc.) call selectors that autorelease boxed `Number` results internally, so a
   non-`nil` receiver requires an active `AutoreleasePool`. `nil` receivers never run an IMP and
   safely return `nil` / `0` / `false` without a pool.
2. **Pool macro pairing.** Pair `POOL_NEW;` with `POOL_DRAIN;` inside the same `{ ... }` block. Wrap
   nested pools in their own nested `{ ... }` blocks, and wrap sequential pools in separate blocks.
   A second `POOL_DRAIN;` in the same block is a safe no-op (the handle was set to `nil`).
3. **Never `return` or `goto` out between `POOL_NEW;` and `POOL_DRAIN;`.** ISO C11 cannot intercept
   early function returns in macros; skipping `POOL_DRAIN` leaves the pool on the stack and a later
   outer drain aborts via `oop_fatal`.

See `docs/api/sugar.md` (published on the Doxygen site under `api_sugar`) and the design spec
`docs/superpowers/specs/2027-01-01-oop-sugar-design.md` for the full 33-macro mapping table.

## API documentation

The full reference is built with [Doxygen](https://www.doxygen.com/) and published to GitHub Pages at **https://lsq6815.github.io/oop-for-c/** on every push to `main` that touches headers or docs (pull requests build it as a check without deploying).

It has two parts:

- **C Runtime API**: generated from Doxygen comments in the public domain headers under `include/oop/` (re-exported by `include/oop/oop.h`), grouped into modules (types, class lifecycle, selectors, methods, properties, messaging, boxing, value entry points).
- **Built-in class selector manual**: English Markdown pages in `docs/api/` compiled into the same site navigation. Because built-in methods like `addObject:` or `setObject:forKey:` are invoked via `send` selectors rather than C functions, their exact selector strings, `args` layout, +1/+0 ownership, and abort conditions are documented there.

To generate locally (requires `doxygen`; install `graphviz` as well for diagrams):

```sh
python scripts/quality.py docs
# or, when Doxygen was found by CMake:
cmake --build build --target docs
```

Output goes to `build/docs/html/index.html` (inside `build/`, never committed). `docs/Doxyfile` sets `WARN_IF_UNDOCUMENTED = YES` and `WARN_AS_ERROR = YES`, so missing doc comments or broken links fail generation. You can override the binary path with the `DOXYGEN` environment variable. Documentation generation is checked in CI (`.github/workflows/docs.yml`) and is intentionally not part of local `pre-commit` / `pre-push` hooks so machines without Doxygen can still commit and push.

## Repository layout

| Path | Contents |
|---|---|
| `include/oop/oop.h` | Core umbrella header (`<oop/oop.h>`); pulls in the domain sub-headers below and never includes sugar |
| `include/oop_sugar/oop_sugar.h` | Optional standalone syntax-sugar header (`<oop_sugar/oop_sugar.h>`) — 33 thin macros over `send` and C entry points |
| `tests/sugar/` | Isolated sugar test suite (`tests/sugar/test_main.c` + modules), built as `oop_sugar_tests` without affecting `oop_tests` |
| `include/oop/oop_types.h`, `oop_class.h`, `oop_method.h`, `oop_property.h`, `oop_message.h`, `oop_value.h` | Public declarations split by domain (types/IMP/constants, classes/lifecycle, selectors/methods, properties, `send`, boxing/string entry points) with Doxygen comments; included via `oop.h`, never included directly |
| `docs/Doxyfile` | Doxygen configuration for HTML generation (`build/docs/html`, warnings as errors) |
| `docs/api/` | English selector reference and MRC/memory rules pages integrated into the Doxygen site |
| `src/oop_internal.h` | Private structs and internal helpers shared by `src/core/` and `src/stdlib/` |
| `src/core/` | OOP runtime core: `runtime.c`, `send.c`, `object.c`, `autorelease_pool.c` |
| `src/stdlib/` | Built-in value types and containers: `boxing.c`, `number.c`, `pointer.c`, `null.c`, `string.c`, `array.c`, `dictionary.c` |
| `tests/` | Self-written test harness and 100+ test cases, including abort-in-subprocess cases and an independent black-box QA suite |
| `bench/` | Self-written C11 microbenchmark harness, pure-core benchmark cases (`bench_core.c`, `bench_runtime.c`, `bench_utility.c`, `bench_composite.c`) and sugar comparison cases (`bench_sugar.c`) |
| `examples/person_core_demo.c` | Pure-core end-to-end demo (`<oop/oop.h>` only, target `oop_demo_core`) |
| `examples/person_sugar_demo.c` | Mirrored sugar version of the demo (`<oop_sugar/oop_sugar.h>`, target `oop_demo_sugar`) |
| `scripts/` | Bash and PowerShell runners that build, run with `--machine`, and pretty-print test/benchmark output |
| `docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md` | Full design document (Chinese) |
| `docs/superpowers/plans/2026-12-31-oop-c-runtime.md` | Implementation plan and task rationale (Chinese) |
| `CMakeLists.txt` | Builds `oop`, `oop_tests`, `oop_sugar_tests`, `oop_demo_core`, `oop_demo_sugar` and `oop_bench` |
| `AGENTS.md` | Working rules for coding agents in this repository |
| `README_zh.md` | Chinese README |

## Design notes and limitations

- **Scope of this first version:** single-threaded runtime (no atomics or locks), C11 standard library only, no compiler extensions or platform APIs, no third-party dependencies.
- **Deliberate non-goals:** exceptions, dynamic method resolution/forwarding, ARC, immutable/mutable container pairs, Unicode code-point or grapheme indexing (String is a byte string with a trailing NUL; UTF-8 passes through unchanged), or declarative class tables / required macro DSLs (only the optional message-only `<oop_sugar/oop_sugar.h>` exists).
- **Memory management is manual.** Reference cycles leak unless broken with a weak field or manual unlinking. `Property` fields with `strong`/`copy` are released automatically by `Object`'s `dealloc`; custom `dealloc` implementations must call `super` (`sendSuper(self, cmd, sel("dealloc"))`).
- **Reentrancy.** Read-only `Array`/`Dictionary` operations that invoke user callbacks (`isEqual:`, `hash`, `description`, `copy`) take retained snapshots first, so callbacks may safely mutate the container; the result reflects the state at call start. Dictionary lookup/mutation callbacks that reentrantly mutate the same dictionary are detected and fail fast with an `oop:` abort.
- **Documentation language.** The design and plan documents are in Chinese; code and identifiers are English. `README_zh.md` is the Chinese counterpart of this file.
