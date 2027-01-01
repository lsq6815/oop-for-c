# AGENTS.md

This file is for coding agents working in this repository. Before changing anything, read this file, the design document, and the implementation plan. The design document is the final authority on semantics.

## Authoritative Documents

- Design document: `docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md`
- Implementation plan: `docs/superpowers/plans/2026-12-31-oop-c-runtime.md`
- Public API: `include/oop/oop.h` (the core public umbrella header; domain declarations live in `include/oop/oop_*.h` sub-headers pulled in by `oop.h`, which external code and tests must not include directly). Optional syntax sugar lives in a separate standalone public header `<oop_sugar/oop_sugar.h>` (`include/oop_sugar/oop_sugar.h`), which callers include explicitly alongside or instead of `<oop/oop.h>` (it includes `<oop/oop.h>` itself).
- Examples (mirrored pair): `examples/person_core_demo.c` (pure core, target `oop_demo_core`) and `examples/person_sugar_demo.c` (sugar version, target `oop_demo_sugar`)
- User documentation: `README.md` (English), `README_zh.md` (Chinese)

## Hard Constraints (Do Not Violate)

- **Pure C11 + standard library only**: compile with `-std=c11 -Wall -Wextra -Wpedantic -Werror`; CMake disables extensions (`CMAKE_C_EXTENSIONS OFF`). No GNU extensions, no platform APIs, no third-party dependencies. `##__VA_ARGS__` is not used in this first version.
- **Single-threaded**: reference counts are plain integers; no locks, no atomics. Do not introduce threading unless the design document is changed first.
- **User classes are built through the runtime only**: use `class_create` / `class_addProperty` / `class_addMethod` / `class_addClassMethod` / `class_replaceMethod` / `class_finalize`. Users must not hand-write struct layouts or vtables. Built-in classes may be hand-crafted (setting `instance_size`, installing methods directly); that is the only exception.
- **One uniform method signature**: every IMP must be `typedef id (*IMP)(id self, Method cmd, const id *args, size_t argc);`. Methods with no meaningful return value return `nil`. `argc` always equals the colon count of `cmd`'s selector, and `cmd` is the Method object actually found by lookup. Silence unused parameters with `(void)param;`.
- **`send` accepts and returns objects only**: arguments and return values must be object pointers (`id`/`Class`/`SEL`/`Method`/`Property` or `nil`). Primitive values cross the boundary only through C function primitives for boxing/unboxing (`box_*` / `unbox_*`, `box_ptr` / `unbox_ptr`, `string_from_*`, `string_cstr`), or the pure C11 `_Generic` macros `box(v)` / `unbox_as(T, obj)` in `oop_value.h` which expand directly to those functions with unchanged +1 ownership and abort rules.
- **Fields are never exposed directly**: a `Property` is the field's runtime object; the getter/setter are ordinary auto-generated Methods invoked through `send`. Do not add a separate ivar descriptor object, and do not support storage-less properties.
- **Fail fast**: contract violations go through `oop_fatal("...")`, which prints `oop: ...` to `stderr` and calls `abort()`. No error codes, no exceptions. `send(nil, ...)` returns `nil`; an unrecognized selector aborts.
- **Fields can only be added before finalization**; methods can be added or replaced both before and after finalization, with no cache and immediate effect. Do not add method caching without updating the design document first.
- **MRC ownership**: methods whose selector's first word is exactly `alloc`, `new`, `copy`, or `mutableCopy` return +1 by default; all others return +0. The resolved `returns_owned` flag is stored on each `Method`. Passing a +1 object to a setter or container does not transfer the caller's +1: the callee retains or copies for itself, and the caller still releases its own reference. Methods that return new +0 objects must run with an active `AutoreleasePool`; pools are created with `alloc`+`init`/`new` and must end with `drain`.
- **Do not break documented boundary behavior**: abstract `Value` requires concrete subclasses to implement `isEqual:`, `hash`, `copy`, and `description`; `Null`/`Selector`/`Method`/`Property` classes are `INTERNAL` and cannot be `alloc`'d directly; the `Null` singleton, classes, metaclasses, Selectors, Methods, and Properties are immortal (`retain`/`release` are no-ops, `retainCount == ULLONG_MAX`, `dealloc` aborts).

## Key Built-in Invariants (Preserve When Modifying Related Code)

- **Instance sizes**: every built-in class and metaclass must have a valid `instance_size` (metaclasses use `sizeof(struct oop_class)`, `Value` uses `sizeof(struct oop_object)`, etc.). `class_finalize`, `oop_finalize_builtin`, and `oop_alloc_raw` enforce a minimum-size guard; do not remove it.
- **Object header / layout**: `struct oop_object` (`isa`, `refcount`, `flags`, `weak_targets`) is the prefix of every object. Field slots are pointer-sized; at finalization, offsets start at the superclass's `instance_size` and are written back to `Property.offset`. Built-in classes may use a struct with extra C fields and set `instance_size` by hand.
- **Destruction sequence**: when the reference count reaches 0 — first set `target = nil` on every weak link pointing to the object and unlink those links from the target's list; then run `dealloc` (field cleanup along the class chain: release strong/copy, unlink and free weak, clear assign); then `free`. Retaining an object while it is being deallocated (refcount 0) is forbidden and aborts.
- **Reentrancy safety (important)**:
  - `Array`'s `containsObject:`, `isEqual:`, `hash`, and `description`: first take a snapshot of the elements with `oop_retain_raw`; every user callback operates only on the local snapshot, which is released item by item before returning. Never read `self->items`/`self->count` across a callback.
  - `Dictionary`'s `isEqual:`, `hash`, `description`, and `copy`: first take a snapshot of the entries with retains, then invoke callbacks.
  - `Dictionary`'s `objectForKey:`, `setObject:forKey:`, and `removeObjectForKey:`: temporarily retain `self`, the key, and any existing key. Before each user callback (`hash`/`isEqual:`/`copy`), record `version`; if `version` changed after the callback, call `oop_fatal("dictionary mutated during key callback")` immediately. Never continue using pre-callback table pointers or indices after a callback. Replacement keeps the new value retained, updates the entry, and bumps `version` before releasing the old value. Removal updates the entry/count and bumps `version` before releasing the old key/value.
  - `Array`/`Dictionary` `removeAllObjects` and `dealloc`: first detach the underlying item/entry array from the object and zero `count`/`items`, then release the elements. `removeAllObjects` must also take a temporary raw retain on `self` so an element's `dealloc` cannot reentrantly deallocate the container.
  - Any mutator that releases an old object must finish updating its own state first, then call `oop_release_raw(old)`, and must not touch the entry/slot/container internals after the release.
  - When changing this code, add a "callback mutates the container" regression test for every new callback path.
- **Object description**: allocate enough space dynamically (class names can be arbitrarily long), use the format `<ClassName: 0xaddress>`, and return an autoreleased String.

## Build and Test

Run from the repository root:

```sh
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/oop_demo_core.exe    # pure-core demo (POSIX: ./build/oop_demo_core)
./build/oop_demo_sugar.exe   # sugar counterpart demo (POSIX: ./build/oop_demo_sugar)
```

- `CMakeLists.txt` uses `file(GLOB CONFIGURE_DEPENDS ...)` for `src/core/*.c`, `src/stdlib/*.c`, `tests/*.c`, and `tests/sugar/*.c`, so new `.c` files in those directories are picked up after reconfiguring. `oop_tests` builds from `tests/*.c` (linking `oop`) and `oop_sugar_tests` builds from `tests/sugar/*.c` plus `tests/test_harness.c` (linking `oop` only, no separate sugar library). Two explicit demo targets are always built from `examples/person_core_demo.c` (`oop_demo_core`) and `examples/person_sugar_demo.c` (`oop_demo_sugar`) and registered with CTest. Thus `ctest` runs `oop_tests`, `oop_sugar_tests`, `oop_demo_core`, and `oop_demo_sugar`; `oop_tests` and `oop_sugar_tests` hold `RESOURCE_LOCK oop_abort_child_log` so parallel `ctest -j` runs cannot race on `.oop_abort_child.log`. The two mirror demos should keep identical observable behavior (their stdout matches byte-for-byte after normalizing `0x...` addresses).
- Changes to library code must add or update tests and run the full `ctest` (it takes about 15–20 seconds because of the abort-child tests). If the visible behavior changes, run `oop_demo_core` and `oop_demo_sugar` manually as well. Never claim completion after only a single test passes.

## Code Quality Tooling

- Toolchain: Python 3 (stdlib-only scripts in `scripts/`), `pre-commit`, and LLVM 23 (`clang-format`, `clang-tidy`). On Windows Scoop LLVM (`scoop install mingw-mstorsjo-llvm-ucrt`) provides a MinGW-native `clang-tidy` that matches GCC headers. Reopen the terminal after installing LLVM to refresh `PATH`; `CLANG_FORMAT` / `CLANG_TIDY` can override the tool path or command name, and `quality.py` also re-reads Windows registry `PATH` as a fallback.
- One-time setup: run `pre-commit install` in the repo root (installs both `pre-commit` and `pre-push` hooks; `.pre-commit-config.yaml` is 100% `repo: local`, so hooks need no network). Do not point `core.hooksPath` elsewhere.
- Hook split:
  - `pre-commit` (changed files, fast, non-mutating): `clang-format --dry-run -Werror`, contract linter on changed `.c/.h` (and CMake checks when `CMakeLists.txt` changes), and trailing-whitespace/final-newline hygiene.
  - `pre-push` (full, short-circuiting): hygiene + contracts + `format-check` + parallel `lint`, then CMake Debug configure/build and full `ctest` (`oop_tests` + `oop_sugar_tests` + `oop_demo_core` + `oop_demo_sugar`).
- Unified runner: `python scripts/quality.py <format|format-check|lint|contracts|hygiene|test|pre-push|all|docs>`. CMake custom targets `format`, `format-check`, `lint` and `check-contracts` exist when Python3 is found; `docs` exists when Doxygen is found. None of them are part of the default build.
- Documentation (`docs` is not in local pre-commit/pre-push, but CI `.github/workflows/docs.yml` builds it with `WARN_AS_ERROR = YES` and deploys to GitHub Pages on `main`):
  - Every public symbol in the domain headers `include/oop/oop_*.h` (all re-exported by umbrella `include/oop/oop.h`) and every public macro in `include/oop_sugar/oop_sugar.h` must carry a Doxygen comment (`/** ... */`) with parameters, return ownership (+1/+0/autoreleased), and abort conditions. Comments and manual pages are written in English.
  - Built-in selectors are not C functions, so their reference lives in Markdown pages under `docs/api/` compiled into the same Doxygen site. Whenever a selector, argument order, return ownership, or abort condition changes, update both the `oop_<name>_install` behavior and the matching `docs/api/*.md` table. Cross-reference pages with `@ref label` and give pages `api_`-prefixed labels.
- Contract linter (`scripts/check_contracts.py`, comments/strings stripped before token scans):
  - Headers: ISO C11 standard headers only (no `<threads.h>`, `<stdatomic.h>`) plus `<oop/oop.h>` (angle or exact quoted `"oop/oop.h"`). `<oop_sugar/oop_sugar.h>` (angle or exact quoted form) is allowed in callers (`tests/`, `bench/`, `examples/`) but **forbidden under `src/` and `include/oop/`** so core runtime code and core headers can never include sugar (backed at compile time by `tests/test_core_header_purity.c`). Angle `<oop/oop_*.h>` sub-headers and other `<oop_sugar/...>` paths are rejected so external code always goes through the umbrella headers. Quoted local headers without path separators: `src/` and `include/` allow simple `.h` names (how `include/oop/oop.h` and sub-headers include sibling `oop_*.h`); `tests/` (including `tests/sugar/`) only `test_harness.h`; `bench/` only `bench_harness.h`; `examples/` none. Never include `oop_internal.h` or `../` from `tests/`, `bench/`, or `examples/`.
  - Bans: `typeof`, `__attribute__`, `__declspec`, `__int128`, `asm`/`__asm__`, `__builtin_*`, `##__VA_ARGS__`, `__VA_OPT__`; platform macros (`_WIN32`, `__linux__`, etc.) in `src/` and `include/`.
  - Invariants: every `oop_register_*_tests` definition must be declared and called in its own suite's driver — core `tests/test_*.c` in `tests/test_main.c`, and (when `tests/sugar/` exists) sugar `tests/sugar/test_*.c` in `tests/sugar/test_main.c`; cross-suite calls fail because each suite scans only its own non-recursive `test_*.c` definitions. `IMP` typedef (in `include/oop/oop_types.h`, checked across `include/oop/*.h`) keeps `(id self, Method cmd, const id *args, size_t argc)`; `CMakeLists.txt` keeps C11, extensions OFF and `-Wall -Wextra -Wpedantic -Werror`.
- Suppressions: prefer fixing warnings cleanly. Use a justified `// NOLINTNEXTLINE(check1,check2): short reason` kept under 100 columns on a single line so clang-format never wraps it away from the next line. Keep `.clang-tidy` exclusions minimal and justified in comments.
- Self-tests for the Python tooling: `python scripts/test_check_contracts.py` and `python scripts/test_quality.py` (CI runs these too).

## Test Conventions

- The harness lives in `tests/test_harness.h` / `tests/test_harness.c`. Core test modules under `tests/` provide `void oop_register_<area>_tests(void)` and are called from `tests/test_main.c`; sugar test modules under `tests/sugar/` are called from `tests/sugar/test_main.c` (with their own driver supporting `--machine` and abort-child dispatch, sharing `test_harness.c`). Sugar tests use the `TSugar` class-name prefix and sugar test-name prefixes (`sugar_lower_`, `sugar_upper_`, `sugar_pool_`).
- Use `TEST_ASSERT(cond)`, `TEST_ASSERT_PTR_EQ(a, b)`, and `TEST_ASSERT_INT_EQ(a, b)` for assertions (macro failures only increment a counter and do not abort, unless a test explicitly requires otherwise).
- `oop_test_add(name, fn, expects_abort)`: cases with `expects_abort == 1` are not run directly by the default loop. Instead, `oop_test_expect_abort(child_name)` spawns `"<argv0> <child_name>"`, redirects the child's `stderr` to `.oop_abort_child.log`, requires a non-normal child status (rejecting 0/-1/1/2) and the `oop:` diagnostic in the log, then deletes the log. For a new expected-abort case, register it with `oop_test_add(..., 1)` and make sure the test actually reaches `oop_fatal`; do not fail an earlier `TEST_ASSERT` inside the case.
- Every non-abort test should call `oop_runtime_init()` itself. Class names are global and immortal, so use unique names per test (existing prefixes include T1…T12, TQA, T8…). New tests need a fresh unique prefix/class names.
- Any test that calls methods returning autoreleased objects (`isEqual:`, `hash`, `count`, `length`, `description`, `allKeys`, `isKindOf:`, `retainCount`, etc.) must create its own top-level `AutoreleasePool` and `drain` it at the end. Do not test the "no pool" behavior unless the case specifically verifies the abort (`expects_abort = 1`).
- Release +1 objects you own (`new`/`alloc`, `box_*`, `string_from_*`, `copy`) explicitly or autorelease them. Do not rely on process exit to reclaim resources (except in abort child cases).
- Core tests and `examples/person_core_demo.c` use only the public header `<oop/oop.h>`; sugar tests and `examples/person_sugar_demo.c` may include `<oop_sugar/oop_sugar.h>` (plus `<oop/oop.h>`; tests also `"test_harness.h"`). Never call internal `oop_*` helpers or include `src/oop_internal.h`, and keep core `tests/*.c` free of `<oop_sugar/oop_sugar.h>` (`tests/test_core_header_purity.c` enforces that `<oop/oop.h>` alone defines none of the 33 sugar macros).
- All reentrancy/abort paths exercised by tests must be deterministic. The fixed `.oop_abort_child.log` file is only safe for sequential single-process test runs; do not run two `oop_tests` or `oop_sugar_tests` processes concurrently in the same working directory outside CTest (CTest serializes both test executables via `RESOURCE_LOCK`).

## Code Style and Modification Notes

- Split files by responsibility: runtime core files live in `src/core/` (`runtime.c`, `send.c`, `object.c`, `autorelease_pool.c`); built-in value types and containers live in `src/stdlib/` (`<class>.c` owns its class and `oop_<class>_install()`). Public declarations belong in the matching domain header under `include/oop/oop_*.h` (re-exported by the umbrella `include/oop/oop.h`, never included directly by callers); private structs and helpers belong in `src/oop_internal.h` (shared by both subdirectories) or as `static` inside the `.c` file.
- Built-in installers are called in order by `src/core/runtime.c::oop_runtime_init` (object, autorelease_pool, number, pointer, null, string, array, dictionary). A new built-in module must add both the declaration and the call.
- Benchmarks: the four core benchmark modules `bench/bench_{core,runtime,utility,composite}.c` stay on `<oop/oop.h>` only (pure core microbenchmark baseline, never rewritten to sugar). Sugar comparison cases live only in `bench/bench_sugar.c` under group `OOP_BENCH_GROUP_SUGAR` (`"Sugar comparison"`); every benchmark case must provide a non-NULL `verify` callback.
- Strings are mutable byte strings (length + trailing `'\0'`, embedded NULs allowed, UTF-8 passed through). Containers are mutable-only. `Dictionary` copies keys on insertion and retains values; keys and values must not be `nil` (use the `Null` singleton to box emptiness).
- `Number` is one class with three tagged storage kinds (signed 64 / unsigned 64 / double); equality and hash are mathematical and consistent across kinds. Boxing, unboxing, and conversion rules are in design section 6.8.
- Macro naming: inside `<oop/oop.h>`, lowercase is for lightweight language-like syntax sugar (`nil`, `sel`, `box`, `unbox_as`) and all-uppercase (with `OOP_` prefix for shared/public macros, or `TEST_` for test harness assertions) is for constants, bit flags, assertions, and statement-like utility macros (`OOP_OWNERSHIP_AUTO`, `TEST_ASSERT`). Authorized exception for the optional standalone sugar header `<oop_sugar/oop_sugar.h>`: lowercase message sugar (`retain`, `release`, `equal`, `hash`, `null`, etc.), full-selector-word uppercase macros without `OOP_` prefix (`OBJECT_ALLOC`, `ARRAY_OBJECT_AT_INDEX`, `DICT_SET_OBJECT_FOR_KEY`, `STRING_BYTE_AT`, ...), and the paired object-like statement macros `POOL_NEW` / `POOL_DRAIN` (sharing block-local `oop_sugar_pool_local`, used as `POOL_NEW;` ... `POOL_DRAIN;`). Sugar never includes `<oop/oop_*.h>` sub-headers directly, never uses variadic macros (`__VA_ARGS__` unused), never wraps `dealloc`, and internal `static inline` helpers are named `oop_sugar_detail_*` inside `#ifndef DOXYGEN_SHOULD_SKIP_THIS`.
- New or changed diagnostics go through `oop_fatal` (which adds the `oop: ` prefix) and include enough locating information (class name, selector name, etc.).
- Commit messages use the existing prefixes: `feat: ...`, `fix: ...`, `test: ...`, `docs: ...`. Never commit `build/`, logs, or temporary files.

## Pre-Completion Checklist

1. Does the corresponding design-document section still hold? If behavior intentionally changes, update the design document first and explain.
2. Are there new tests covering the behavior and failure paths? Does each abort path actually reach `abort` through `oop_fatal`?
3. Does `cmake --build build` produce zero warnings, and does `ctest --test-dir build --output-on-failure` pass completely (including `oop_demo_core` and `oop_demo_sugar`)?
4. Did you avoid compiler extensions, platform APIs, third-party dependencies, and any opening for user-written structs/vtables?
5. Are memory, reference counts, weak links, and autorelease balanced? Do callback and reentrancy paths satisfy the invariants above?
6. Does `python scripts/quality.py pre-push` pass completely (or at minimum `format-check`, `contracts`, `lint`, build and `ctest`)?
