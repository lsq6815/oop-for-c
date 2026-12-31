# OOP-for-C Runtime Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 用纯 C11 实现设计文档中的完整自洽 OOP 运行时、全部基础类、单元测试与一个完整示例程序。

**Architecture:** 薄内核（参考 Objective-C runtime）提供 C 原语；所有对象共享带头，类对象是元类的实例；方法与属性是运行时对象；`send` 变参派发只传/只回对象；单线程完整 MRC（weak 自动置 nil、autorelease 池）；内置类手工打底，用户类只通过过程式 runtime 原语组装。

**Tech Stack:** C11、CMake、GCC 15.2（MinGW）、Ninja、自写小型测试驱动；无第三方依赖。

**Spec:** `docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md`（执行者必须同时阅读本计划与设计文档；设计文档是语义的最终依据）

## Global Constraints

- 只使用标准 C11 与标准库；GCC 编译选项 `-std=c11 -Wall -Wextra -Wpedantic -Werror`，`CMAKE_C_EXTENSIONS OFF`；不用 GNU 扩展、不用平台 API、不引入第三方库；`##__VA_ARGS__` 第一版不使用。
- 单线程；引用计数为普通 `size_t`；无锁、无原子操作。
- 所有违反契约的运行时用法通过 `oop_fatal` 打印 `oop: <消息>\n` 到 `stderr` 后 `abort()`；不返回错误码。
- 方法 C 实现统一为 `typedef id (*IMP)(id self, Method _cmd, const id *args, size_t argc);`；无返回值语义的方法返回 `nil`；参数个数恒等于 `_cmd` 选择器的冒号数；未使用的参数用 `(void)param;` 消警告。
- 所有对象句柄类型（`id`、`Class`、`SEL`、`Method`、`Property` 及各对象变量）都是 `id` 的 typedef 别名；`nil` 是 `((id)0)`。
- 测试：每个用例函数自己创建并 `drain` 所需顶层 `AutoreleasePool`（除非专门测试无池行为）；类名全局唯一、永生，用例名互不重复；测试不得依赖进程退出回收资源。
- 仓库目前不是 git 仓库：本计划不包含 git commit 步骤。每个任务以“构建 + 全部测试通过”为完成点；如执行前初始化 git，可在每个任务末尾作为一个提交。
- 构建命令（仓库根目录）：
  - 配置：`cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug`
  - 构建：`cmake --build build`
  - 测试：`ctest --test-dir build --output-on-failure`
- 公共头 `include/oop/oop.h` 在 Task 1 一次写全设计文档 6.4/6.8 的全部公开声明；后续任务只实现，不再改公共签名。内部实现文件按任务逐步加入 `CMakeLists.txt` 与 `src/oop_internal.h`。

## Review Focus

以下是最容易出错、但设计文档未用专门测试点名的五类情形；每一条都在对应任务的测试里有断言：

1. **同一个对象重复写入**：strong/copy setter 把属性再次设为当前值、Array 用当前元素替换该位置、Dictionary 用同一个值对象覆盖同一个键——都必须先取得新所有权（retain 或跳过同指针）再释放旧所有权，不能出现“释放后 retain 同一对象”。（Task 8 / 10 / 11 的测试）
2. **三层以上的 `super` 链**：C 的方法调父类 B，B 的方法再调父类 A；每一层都必须用“本次实际找到的 Method”作为 `_cmd`，`sendSuper` 的起点必须是该 Method 所属类的父类，否则会自递归或跳过一层。类方法 `super` 还要携带参数。（Task 2 的测试）
3. **String 自己追加自己且触发扩容**：`appendString:` 的参数与接收者是同一个 String，扩容后旧指针失效，必须用新缓冲区和原长度正确复制，结果应为内容翻倍。（Task 6 的测试）
4. **池 drain 期间的重入**：drain 先把池弹栈再逐个 release；被释放对象的 `dealloc` 里 `autorelease` 的新对象必须落进外层池，而不是已弹出的内层池。（Task 3 的测试）
5. **Dictionary 删除后再插入与扩容**：删除留下墓碑或回移后，后续 `objectForKey:`/`setObject:forKey:` 的探测链不能断；大量插入、删除、重新插入、再查询都要正确。（Task 11 的增长测试）

---

### Task 1: 构建骨架、测试驱动、运行时引导、类/元类图与选择器

**Files:**
- Create: `CMakeLists.txt`
- Create: `include/oop/oop.h`
- Create: `src/oop_internal.h`
- Create: `src/runtime.c`
- Create: `tests/test_harness.h`
- Create: `tests/test_harness.c`
- Create: `tests/test_main.c`
- Create: `tests/test_runtime.c`

**Interfaces:**
- Consumes: 无。
- Produces（公开）：`void oop_runtime_init(void)`、`Class object_getClass(id)`、`const char *class_getName(Class)`、`Class class_getSuperclass(Class)`、`Class class_getMetaclass(Class)`、`size_t class_getInstanceSize(Class)`、`int class_isFinalized(Class)`、`Class class_create(const char *name, Class superclass)`、`void class_finalize(Class)`、`SEL sel_registerName(const char *name)`、`const char *sel_getName(SEL)`、`size_t sel_getArity(SEL)`、宏 `sel(name)`；全局 `Class Object, ObjectMeta, Value, Number, Pointer, Null, String, Array, Dictionary, AutoreleasePool, SelectorClass, MethodClass, PropertyClass`。
- Produces（内部，`oop_internal.h`）：`struct oop_object`、`struct oop_class`、标志常量 `OOP_OBJ_IMMORTAL` 与 `OOP_CLASS_FINALIZED|ABSTRACT|INTERNAL|METACLASS`、`_Noreturn void oop_fatal(const char *, ...)`、`void oop_ensure_init(void)`、`int oop_is_class_object(id)`、`void oop_finalize_builtin(Class)`。
- Produces（测试驱动）：`void oop_test_add(const char *name, OopTestFn fn, int expects_abort)`、`void oop_test_expect_abort(const char *child_name)`、`const OopTestCase *oop_test_all(int *count)`、`extern int oop_test_failures`、宏 `TEST_ASSERT(cond)` / `TEST_ASSERT_PTR_EQ(a,b)` / `TEST_ASSERT_INT_EQ(a,b)`；各测试模块导出 `void oop_register_<area>_tests(void)`。

- [ ] **Step 1: 建构建与测试基础设施**

`CMakeLists.txt` 初版（后续任务往两个源列表里加文件）：

```cmake
cmake_minimum_required(VERSION 3.20)
project(oop_c C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
add_library(oop STATIC src/runtime.c)
target_include_directories(oop PUBLIC include PRIVATE src)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(oop PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
enable_testing()
add_executable(oop_tests tests/test_main.c tests/test_harness.c tests/test_runtime.c)
target_link_libraries(oop_tests PRIVATE oop)
target_include_directories(oop_tests PRIVATE tests)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(oop_tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME oop_tests COMMAND oop_tests)
```

`tests/test_harness.h` 必须提供：

```c
#ifndef OOP_TEST_HARNESS_H
#define OOP_TEST_HARNESS_H
#include <stdio.h>
typedef void (*OopTestFn)(void);
typedef struct { const char *name; OopTestFn fn; int expects_abort; } OopTestCase;
void oop_test_add(const char *name, OopTestFn fn, int expects_abort);
void oop_test_set_argv0(const char *argv0);
void oop_test_expect_abort(const char *child_name);
const OopTestCase *oop_test_all(int *count);
extern int oop_test_failures;
#define TEST_ASSERT(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); oop_test_failures++; } } while (0)
#define TEST_ASSERT_PTR_EQ(a, b) do { const void *oop_a_ = (const void *)(a); const void *oop_b_ = (const void *)(b); if (oop_a_ != oop_b_) { fprintf(stderr, "FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); oop_test_failures++; } } while (0)
#define TEST_ASSERT_INT_EQ(a, b) do { long long oop_a_ = (long long)(a); long long oop_b_ = (long long)(b); if (oop_a_ != oop_b_) { fprintf(stderr, "FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, oop_a_, oop_b_); oop_test_failures++; } } while (0)
#endif
```

`tests/test_harness.c`：固定容量 512 的静态用例表；`oop_test_add` 越界即 `abort()`；`oop_test_expect_abort(child)` 用 `snprintf` 拼出 `"\"<argv0>\" <child>"` 后调 `system()`，返回值为 `0` 或 `-1` 记一次失败。`tests/test_main.c`：保存 `argv[0]`，调用各 `oop_register_*_tests()`；带一个参数时按名字找到用例并直接执行（子进程模式）；无参数时只跑 `expects_abort == 0` 的用例，每个用例重置 `oop_test_failures`，打印 `RUN/PASS/FAIL`，有失败返回 1。

- [ ] **Step 2: 写失败测试 `tests/test_runtime.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static void test_runtime_init_and_root_graph(void) {
    oop_runtime_init();
    oop_runtime_init(); /* idempotent */
    TEST_ASSERT_PTR_EQ(object_getClass(Object), ObjectMeta);
    TEST_ASSERT_PTR_EQ(object_getClass(ObjectMeta), ObjectMeta);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Object), nil);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(ObjectMeta), Object);
    TEST_ASSERT_PTR_EQ(class_getMetaclass(Object), ObjectMeta);
    TEST_ASSERT_PTR_EQ(class_getMetaclass(ObjectMeta), ObjectMeta);
    TEST_ASSERT_PTR_EQ(object_getClass(nil), nil);
    TEST_ASSERT(strcmp(class_getName(Object), "Object") == 0);
    TEST_ASSERT(strcmp(class_getName(ObjectMeta), "ObjectMeta") == 0);
    TEST_ASSERT(class_isFinalized(Object));
    Class person = class_create("T1Person", Object);
    TEST_ASSERT(!class_isFinalized(person));
    class_finalize(person);
    TEST_ASSERT(class_isFinalized(person));
    class_finalize(person);
    TEST_ASSERT_INT_EQ(class_getInstanceSize(person), class_getInstanceSize(Object));
}

static void test_builtin_classes_graph(void) {
    oop_runtime_init();
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Value), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Number), Value);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Pointer), Value);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Null), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(String), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Array), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(Dictionary), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(AutoreleasePool), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(SelectorClass), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(MethodClass), Object);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(PropertyClass), Object);
    TEST_ASSERT_PTR_EQ(object_getClass(Number), class_getMetaclass(Number));
    TEST_ASSERT_PTR_EQ(object_getClass(class_getMetaclass(Number)), ObjectMeta);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(class_getMetaclass(Number)), class_getMetaclass(Value));
    TEST_ASSERT(strcmp(class_getName(class_getMetaclass(Number)), "NumberMeta") == 0);
    TEST_ASSERT_PTR_EQ(object_getClass(class_getMetaclass(Number)), ObjectMeta);
}

static void test_selector_interning_and_arity(void) {
    oop_runtime_init();
    SEL a = sel_registerName("setObject:forKey:");
    SEL b = sel("setObject:forKey:");
    TEST_ASSERT_PTR_EQ(a, b);
    TEST_ASSERT_PTR_EQ(a, sel_registerName("setObject:forKey:"));
    TEST_ASSERT(strcmp(sel_getName(a), "setObject:forKey:") == 0);
    TEST_ASSERT_INT_EQ(sel_getArity(a), 2);
    TEST_ASSERT_INT_EQ(sel_getArity(sel("init")), 0);
    TEST_ASSERT_PTR_EQ(object_getClass(a), SelectorClass);
}

static void test_class_create_user_class(void) {
    oop_runtime_init();
    Class p = class_create("T1Account", Object);
    TEST_ASSERT(strcmp(class_getName(p), "T1Account") == 0);
    TEST_ASSERT(strcmp(class_getName(class_getMetaclass(p)), "T1AccountMeta") == 0);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(p), Object);
    TEST_ASSERT_PTR_EQ(class_getMetaclass(p), object_getClass(p));
    TEST_ASSERT_PTR_EQ(object_getClass(class_getMetaclass(p)), ObjectMeta);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(class_getMetaclass(p)), ObjectMeta);
    TEST_ASSERT_PTR_EQ(class_getSuperclass(class_getMetaclass(p)), object_getClass(Object));
    TEST_ASSERT(object_getClass(p) != p);
}

static void test_abort_duplicate_class(void) {
    oop_runtime_init();
    (void)class_create("T1Dup", Object);
    (void)class_create("T1Dup", Object);
}

static void test_abort_nil_superclass(void) {
    oop_runtime_init();
    (void)class_create("T1NoSuper", nil);
}

void oop_register_runtime_tests(void) {
    oop_test_add("runtime_init_and_root_graph", test_runtime_init_and_root_graph, 0);
    oop_test_add("builtin_classes_graph", test_builtin_classes_graph, 0);
    oop_test_add("selector_interning_and_arity", test_selector_interning_and_arity, 0);
    oop_test_add("class_create_user_class", test_class_create_user_class, 0);
    oop_test_add("abort_duplicate_class", test_abort_duplicate_class, 1);
    oop_test_add("abort_nil_superclass", test_abort_nil_superclass, 1);
}
```

- [ ] **Step 3: 运行测试确认失败**

Run: `cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug; cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 构建失败（`src/runtime.c` / 公共头未实现）。

- [ ] **Step 4: 写公共头 `include/oop/oop.h`（完整版）**

按设计文档 6.4.1、6.8 写全：基本类型与 `nil`；`OOP_OWNERSHIP_AUTO/OOP_RETURNS_*`；`OOP_PROP_STRONG/WEAK/COPY/ASSIGN`；`extern Class ...` 全部内置类全局（描述类用 `SelectorClass/MethodClass/PropertyClass`）；全部运行时函数、方法/属性查询、`send/sendSuper`、全部 `box_*`/`unbox_*`、`box_ptr/unbox_ptr`、`string_from_cstr/string_from_bytes/string_cstr/null_object`；宏 `sel(name)`。

- [ ] **Step 5: 实现 `src/oop_internal.h` 与 `src/runtime.c`（本任务部分）**

内部头：`struct oop_object`（`isa`、`refcount`、`flags`、`weak_targets`）、`struct oop_class`（`base`、`name`、`superclass`、`methods`、`properties`、`instance_size`、`class_flags`、`required_selectors`；`isa_metaclass` 字段可省，统一读 `base.isa`）、`struct oop_selector`、`struct oop_method`（`base`、`name`、`imp`、`owner`、`returns_owned`、`property`、`next`）；`oop_fatal`（`vfprintf` 加 `oop: ` 前缀、换行、`abort()`）、`oop_ensure_init`、`oop_is_class_object`（`obj != nil && (object_getClass(obj) 对应的类对象带 METACLASS 标志)`）、`oop_finalize_builtin`。

`runtime.c`：
- 静态状态 `g_state`（0 未初始化 / 1 初始化中 / 2 已初始化）；`oop_ensure_init` 在 `g_state == 0` 时调用 `oop_runtime_init`。
- 全局类注册表（动态数组，保存所有类与元类对象，用于重名检查）；类/元类/选择器/方法对象均 `calloc` 分配、内存不足 `oop_fatal`，对象头 `flags |= OOP_OBJ_IMMORTAL`；类名与元类名（`"<name>Meta"`）各自 `strdup` 保存。
- `oop_runtime_init` 顺序：`g_state == 1` → 手工创建 `ObjectMeta`（`isa = 自身`、`superclass` 稍后为 `Object`、`METACLASS|FINALIZED|IMMORTAL`）与 `Object`（`isa = ObjectMeta`、`superclass = nil`、`FINALIZED|IMMORTAL`、`instance_size = sizeof(struct oop_object)`），再设 `ObjectMeta->superclass = Object`；按设计继承图创建其余内置类（自动建元类：`isa = ObjectMeta`、`superclass = 父类的 isa`、名字 `"<name>Meta"`、`METACLASS`）；置 `Value` 为 `ABSTRACT`，`Null`/`SelectorClass`/`MethodClass`/`PropertyClass` 为 `INTERNAL`；把 `Value` 与三个描述类标记 `FINALIZED`；`g_state = 2`。`ObjectMeta`/`Object` 的 `instance_size`：`ObjectMeta` 为 `sizeof(struct oop_class)`，`Object` 为 `sizeof(struct oop_object)`。
- `sel_registerName(name)`：`oop_ensure_init()`；空名或 nil → `oop_fatal`；线性查驻留表（名字逐字节比较），否则新建 `struct oop_selector`（`isa = SelectorClass`、复制名字、`arity` 为 `':'` 个数）并追加驻留表；`sel_getName` / `sel_getArity` 对 nil 或非 Selector 终止。
- `class_create(name, superclass)`：`oop_ensure_init`；nil/空名、`superclass` 非类对象、`superclass` 是元类或 `INTERNAL`、名字与已有类或元类重复 → `oop_fatal`；创建类与元类、登记名字；新类 `FINALIZED` 位为 0。
- `class_finalize(cls)`：`oop_ensure_init`；校验类对象；元类或已定型直接返回；父类未定型先递归定型；`size = superclass->instance_size`（属性偏移计算留到 Task 8，此处只设 `instance_size = size`）；置 `FINALIZED`。
- `oop_finalize_builtin(cls)`：本任务中只置 `FINALIZED`（Task 7 再补必须实现检查）。
- 查询：`object_getClass(nil)==nil`；`class_getName`、`class_getSuperclass`、`class_getMetaclass(cls)=object_getClass(cls)`；`class_getInstanceSize(cls)` 对未定型类先 `class_finalize(cls)`；`class_isFinalized`。参数不是类对象时 `oop_fatal`。

- [ ] **Step 6: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 6 个用例全部 PASS（包括两个子进程中止用例）。

---

### Task 2: 方法运行时、查找、`send` / `sendSuper` 与所有权标志

**Files:**
- Modify: `src/oop_internal.h`, `src/runtime.c`, `CMakeLists.txt`, `tests/test_main.c`
- Create: `src/send.c`, `tests/test_dispatch.c`

**Interfaces:**
- Consumes: Task 1 的类/元类/选择器。
- Produces（公开）：`Method class_getMethod(Class, SEL)`、`IMP class_getMethodImplementation(Class, SEL)`、`void class_addMethod(Class, SEL, IMP, int returns_owned)`、`void class_addClassMethod(Class, SEL, IMP, int returns_owned)`、`void class_replaceMethod(Class, SEL, IMP, int returns_owned)`、`SEL method_getName(Method)`、`IMP method_getImplementation(Method)`、`Class method_getOwner(Method)`、`int method_returnsOwned(Method)`、`id send(id receiver, SEL name, ...)`、`id sendSuper(id receiver, Method _cmd, SEL name, ...)`。
- Produces（内部）：`Method oop_lookup_method(Class start, SEL name)`（沿 `superclass` 链线性查自身方法表；未找到返回 nil）。

- [ ] **Step 1: 写失败测试 `tests/test_dispatch.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"

static Class g_d2_base, g_d2_mid, g_d2_leaf;

static id ret_self(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc; return self;
}
static id ret_first(id self, Method _cmd, const id *args, size_t argc) {
    (void)self; (void)_cmd; (void)argc; return args[0];
}
static id pick_second(id self, Method _cmd, const id *args, size_t argc) {
    (void)self;
    TEST_ASSERT_INT_EQ(argc, 2);
    TEST_ASSERT_PTR_EQ(method_getName(_cmd), sel("pick:second:"));
    return args[1];
}
static id base_level(id self, Method _cmd, const id *args, size_t argc) {
    (void)self; (void)args; (void)argc;
    TEST_ASSERT_PTR_EQ(method_getOwner(_cmd), class_getMetaclass(g_d2_base));
    return g_d2_base;
}
static id mid_level(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    TEST_ASSERT_PTR_EQ(method_getOwner(_cmd), class_getMetaclass(g_d2_mid));
    return sendSuper(self, _cmd, sel("level"));
}
static id leaf_level(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    TEST_ASSERT_PTR_EQ(method_getOwner(_cmd), class_getMetaclass(g_d2_leaf));
    return sendSuper(self, _cmd, sel("level"));
}
static id leaf_pick_super(id self, Method _cmd, const id *args, size_t argc) {
    TEST_ASSERT_INT_EQ(argc, 2);
    return sendSuper(self, _cmd, sel("pick:second:"), args[0], args[1]);
}
static id no_super_impl(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    return sendSuper(self, _cmd, sel("nope"));
}
static id sum17(id self, Method _cmd, const id *args, size_t argc) {
    (void)self; (void)_cmd;
    TEST_ASSERT_INT_EQ(argc, 17);
    return args[16];
}

static void test_send_arity_and_nil_receiver(void) {
    oop_runtime_init();
    Class a = class_create("T2A", Object);
    Class b = class_create("T2B", Object);
    class_addClassMethod(a, sel("pick:second:"), pick_second, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(a, sel("pick:second:"), b, a), a);
    TEST_ASSERT_PTR_EQ(send(nil, sel("noSuchSelector:atAll:"), a), nil);
}
static void test_super_three_levels_and_with_args(void) {
    oop_runtime_init();
    g_d2_base = class_create("T2Base", Object);
    g_d2_mid = class_create("T2Mid", g_d2_base);
    g_d2_leaf = class_create("T2Leaf", g_d2_mid);
    class_addClassMethod(g_d2_base, sel("level"), base_level, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_d2_mid, sel("level"), mid_level, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_d2_leaf, sel("level"), leaf_level, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(g_d2_mid, sel("level")), g_d2_base);
    TEST_ASSERT_PTR_EQ(send(g_d2_leaf, sel("level")), g_d2_base);
    TEST_ASSERT_PTR_EQ(send(g_d2_base, sel("level")), g_d2_base);
    class_addClassMethod(g_d2_base, sel("pick:second:"), pick_second, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_d2_leaf, sel("pick:second:"), leaf_pick_super, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(g_d2_leaf, sel("pick:second:"), g_d2_mid, g_d2_base), g_d2_base);
}
static void test_many_arguments(void) {
    oop_runtime_init();
    Class c = class_create("T2Many", Object);
    class_addClassMethod(c, sel("a:b:c:d:e:f:g:h:i:j:k:l:m:n:o:p:q:"), sum17, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(c, sel("a:b:c:d:e:f:g:h:i:j:k:l:m:n:o:p:q:"),
        c, c, c, c, c, c, c, c, c, c, c, c, c, c, c, c, Object), Object);
}
static void test_replace_method_and_ownership_flags(void) {
    oop_runtime_init();
    Class c = class_create("T2Flags", Object);
    class_addClassMethod(c, sel("copy"), ret_self, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(c, sel("copyThing:"), ret_first, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(c, sel("newValue:"), ret_first, OOP_RETURNS_OWNED);
    class_addClassMethod(c, sel("allocate:"), ret_first, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_INT_EQ(method_returnsOwned(class_getMethod(object_getClass(c), sel("copy"))), 1);
    TEST_ASSERT_INT_EQ(method_returnsOwned(class_getMethod(object_getClass(c), sel("copyThing:"))), 0);
    TEST_ASSERT_INT_EQ(method_returnsOwned(class_getMethod(object_getClass(c), sel("newValue:"))), 1);
    TEST_ASSERT_INT_EQ(method_returnsOwned(class_getMethod(object_getClass(c), sel("allocate:"))), 0);
    class_addClassMethod(c, sel("pick:second:"), pick_second, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(c, sel("pick:second:"), c, Object), Object);
    class_replaceMethod(object_getClass(c), sel("pick:second:"), ret_first, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(c, sel("pick:second:"), c, Object), c);
    class_replaceMethod(object_getClass(c), sel("fresh"), ret_self, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(c, sel("fresh")), c);
    TEST_ASSERT_PTR_EQ(class_getMethod(object_getClass(c), sel("fresh")), class_getMethod(object_getClass(c), sel("fresh")));
    TEST_ASSERT(method_getImplementation(class_getMethod(object_getClass(c), sel("fresh"))) == ret_self);
}
/* abort children: unknown selector; duplicate method; super with no implementation */
static void test_abort_unknown_selector(void) { oop_runtime_init(); (void)send((id)Object, sel("noSuchMethod")); }
static void test_abort_duplicate_method(void) {
    oop_runtime_init();
    Class c = class_create("T2DupM", Object);
    class_addClassMethod(c, sel("twice"), ret_self, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(c, sel("twice"), ret_self, OOP_OWNERSHIP_AUTO);
}
static void test_abort_super_without_implementation(void) {
    oop_runtime_init();
    Class c = class_create("T2NoSuper", Object);
    class_addClassMethod(c, sel("nope"), no_super_impl, OOP_OWNERSHIP_AUTO);
    (void)send(c, sel("nope"));
}

void oop_register_dispatch_tests(void) {
    oop_test_add("send_arity_and_nil_receiver", test_send_arity_and_nil_receiver, 0);
    oop_test_add("super_three_levels_and_with_args", test_super_three_levels_and_with_args, 0);
    oop_test_add("many_arguments", test_many_arguments, 0);
    oop_test_add("replace_method_and_ownership_flags", test_replace_method_and_ownership_flags, 0);
    oop_test_add("abort_unknown_selector", test_abort_unknown_selector, 1);
    oop_test_add("abort_duplicate_method", test_abort_duplicate_method, 1);
    oop_test_add("abort_super_without_implementation", test_abort_super_without_implementation, 1);
}
```

- [ ] **Step 2: 运行测试确认失败**

Run: `cmake --build build` → 链接失败（`send` 等未定义）；`tests/test_main.c` 需已调用 `oop_register_dispatch_tests()` 并在 CMake 加入 `src/send.c`、`tests/test_dispatch.c`。

- [ ] **Step 3: 实现方法表与派发**

`runtime.c`：
- `oop_default_returns_owned(SEL)`：取 `sel_getName`，取第一个 `':'` 前（或整个）名字子串，与 `"alloc"`、`"new"`、`"copy"`、`"mutableCopy"` 精确比较，命中返回 1，否则 0。
- 内部 `oop_new_method(owner, name, imp, returns_owned, property)`：校验 `returns_owned` 为 -1/0/1，-1 用默认推导；分配 `struct oop_method`（`isa = MethodClass`、`IMMORTAL`）；`next = NULL`。
- `class_addMethod`：`oop_ensure_init`；校验 `cls` 是类对象、`name` 非 nil 且是 Selector、`imp` 非 nil；仅在本类自身方法表查重名，存在则 `oop_fatal`；新 Method 头插或尾插（顺序无关）。
- `class_addClassMethod`：校验 `cls` 是非元类类对象；对 `object_getClass(cls)` 调 `class_addMethod`。
- `class_replaceMethod`：校验同上；在本类自身方法表找同名 Method：找到则新建 Method 并替换链表节点（旧 Method 永生但脱离表），找不到则等同 `class_addMethod`。
- `class_getMethod`：`oop_lookup_method(cls, name)`；`class_getMethodImplementation` 返回 `m ? ((struct oop_method *)m)->imp : NULL`。`method_getName/Implementation/Owner/returnsOwned` 先校验参数是 Method 类的实例，否则 `oop_fatal`。

`send.c`：
- `oop_lookup_method` 按接口实现。
- `send`：`receiver == nil` 立即返回 nil；`name == nil` 终止；`oop_ensure_init`；`argc = sel_getArity(name)`；`va_start` 读 `argc` 个 `id` 到栈数组（>16 用 `malloc`，调用后释放）；从 `object_getClass(receiver)` 查 `name`；未找到打印 `unrecognized selector "<sel>" sent to instance of class "<class name>"` 后 `abort()`；调用 `m->imp(receiver, m, argv, argc)`。
- `sendSuper`：`receiver == nil` 返回 nil；`_cmd` 必须是 Method、`name` 非 nil；起点 `class_getSuperclass(method_getOwner(_cmd))`；从起点 `oop_lookup_method`，找不到（含起点 nil）打印诊断并 `abort()`；参数读取、调用同 `send`，找到的 Method 作为新 `_cmd`。

- [ ] **Step 4: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 原 6 个 + 新 7 个全部 PASS。

---

### Task 3: Object 生命周期、引用计数、AutoreleasePool 与定型后方法增改

**Files:**
- Modify: `src/oop_internal.h`, `src/runtime.c`, `CMakeLists.txt`, `tests/test_main.c`
- Create: `src/object.c`, `src/autorelease_pool.c`, `tests/test_object_mrc.c`

**Interfaces:**
- Consumes: Task 2 的 `send`、`oop_lookup_method`、方法注册。
- Produces（公开，`Object`/`ObjectMeta` 本任务安装的方法）：类方法 `alloc`、`new`、`class`、`superclass`；实例方法 `init`、`dealloc`、`retain`、`release`、`autorelease`、`class`、`superclass`；`AutoreleasePool` 全部方法（`init`、`drain`、覆盖的 `retain`/`release`/`autorelease`、`dealloc`）。
- Produces（内部）：`void oop_retain_raw(id)`、`void oop_release_raw(id)`、`id oop_alloc_raw(Class)`（按 `cls->instance_size` `calloc`，设 `isa`、`refcount = 1`、`flags = 0`，不检查抽象/定型）、`void oop_autorelease_add(id)`、`id oop_autorelease_return(id)`（add 后原样返回）、`void oop_object_install(void)`、`void oop_autorelease_pool_install(void)`；`struct oop_autorelease_pool { struct oop_object base; id *objects; size_t count; size_t capacity; id previous; int active; };`
- 改 `oop_runtime_init`：在创建完内置类后依次调用 `oop_object_install()`、`oop_autorelease_pool_install()`。

- [ ] **Step 1: 写失败测试 `tests/test_object_mrc.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static int g_mrc_deallocs;
static int g_mrc_y_deallocs;
static char g_mrc_log[32];
static int g_mrc_log_len;
static Class g_mrc_y_class;

static void log_dealloc(char c) { if (g_mrc_log_len < 31) { g_mrc_log[g_mrc_log_len++] = c; g_mrc_log[g_mrc_log_len] = '\0'; } }
static id counted_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; g_mrc_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static id log1_dealloc(id self, Method _cmd, const id *args, size_t argc) { (void)args; (void)argc; log_dealloc('1'); return sendSuper(self, _cmd, sel("dealloc")); }
static id log2_dealloc(id self, Method _cmd, const id *args, size_t argc) { (void)args; (void)argc; log_dealloc('2'); return sendSuper(self, _cmd, sel("dealloc")); }
static id log3_dealloc(id self, Method _cmd, const id *args, size_t argc) { (void)args; (void)argc; log_dealloc('3'); return sendSuper(self, _cmd, sel("dealloc")); }
static id logy_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; log_dealloc('y'); g_mrc_y_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static id logx_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; log_dealloc('x');
    id y = send(g_mrc_y_class, sel("new"));
    send(y, sel("autorelease"));             /* inner pool is already popped: y must go to outer pool */
    return sendSuper(self, _cmd, sel("dealloc"));
}
static id mrc_live_v1(id self, Method _cmd, const id *args, size_t argc) { (void)_cmd; (void)args; (void)argc; return self; }
static id mrc_live_v2(id self, Method _cmd, const id *args, size_t argc) { (void)self; (void)_cmd; (void)argc; return args[0]; }

static void test_alloc_init_class_and_superclass(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    Class p = class_create("T3Person", Object);
    id o = send(send(p, sel("alloc")), sel("init"));
    id o2 = send(p, sel("new"));
    TEST_ASSERT(o != nil && o2 != nil);
    TEST_ASSERT_PTR_EQ(send(o, sel("class")), p);
    TEST_ASSERT_PTR_EQ(send(p, sel("class")), p);
    TEST_ASSERT_PTR_EQ(send(o, sel("superclass")), Object);
    TEST_ASSERT_PTR_EQ(send(p, sel("superclass")), Object);
    TEST_ASSERT_PTR_EQ(send(o2, sel("class")), p);
    send(o, sel("release")); send(o2, sel("release")); send(pool, sel("drain"));
}
static void test_refcount_and_custom_dealloc(void) {
    oop_runtime_init();
    g_mrc_deallocs = 0;
    Class k = class_create("T3Counted", Object);
    class_addMethod(k, sel("dealloc"), counted_dealloc, OOP_OWNERSHIP_AUTO);
    id o = send(k, sel("new"));
    TEST_ASSERT_PTR_EQ(send(o, sel("retain")), o);
    TEST_ASSERT_INT_EQ(g_mrc_deallocs, 0);
    TEST_ASSERT_PTR_EQ(send(o, sel("release")), nil);
    TEST_ASSERT_INT_EQ(g_mrc_deallocs, 0);
    TEST_ASSERT_PTR_EQ(send(o, sel("release")), nil);
    TEST_ASSERT_INT_EQ(g_mrc_deallocs, 1);
}
static void test_add_replace_method_after_finalize_with_live_instance(void) {
    oop_runtime_init();
    Class l = class_create("T3Live", Object);
    id obj = send(l, sel("new"));
    TEST_ASSERT(class_isFinalized(l));
    class_addMethod(l, sel("echo:"), mrc_live_v1, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(obj, sel("echo:"), Object), obj);
    class_replaceMethod(l, sel("echo:"), mrc_live_v2, OOP_OWNERSHIP_AUTO);
    TEST_ASSERT_PTR_EQ(send(obj, sel("echo:"), Object), Object);
    send(obj, sel("release"));
}
static void test_autorelease_pool_basic(void) {
    oop_runtime_init();
    g_mrc_deallocs = 0;
    Class d = class_create("T3PoolObj", Object);
    class_addMethod(d, sel("dealloc"), counted_dealloc, OOP_OWNERSHIP_AUTO);
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    id a = send(d, sel("new")); id b = send(d, sel("new"));
    TEST_ASSERT_PTR_EQ(send(a, sel("autorelease")), a);
    send(b, sel("autorelease"));
    TEST_ASSERT_INT_EQ(g_mrc_deallocs, 0);
    send(pool, sel("drain"));
    TEST_ASSERT_INT_EQ(g_mrc_deallocs, 2);
}
static void test_nested_pools_fifo_and_dealloc_autorelease(void) {
    oop_runtime_init();
    g_mrc_log_len = 0; g_mrc_log[0] = '\0'; g_mrc_y_deallocs = 0;
    Class c1 = class_create("T3Log1", Object);
    Class c2 = class_create("T3Log2", Object);
    Class c3 = class_create("T3Log3", Object);
    Class cx = class_create("T3LogX", Object);
    class_addMethod(c1, sel("dealloc"), log1_dealloc, OOP_OWNERSHIP_AUTO);
    class_addMethod(c2, sel("dealloc"), log2_dealloc, OOP_OWNERSHIP_AUTO);
    class_addMethod(c3, sel("dealloc"), log3_dealloc, OOP_OWNERSHIP_AUTO);
    class_addMethod(cx, sel("dealloc"), logx_dealloc, OOP_OWNERSHIP_AUTO);
    g_mrc_y_class = class_create("T3LogY", Object);
    class_addMethod(g_mrc_y_class, sel("dealloc"), logy_dealloc, OOP_OWNERSHIP_AUTO);
    id outer = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    id o1 = send(c1, sel("new")); send(o1, sel("autorelease"));
    id inner = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    id o2 = send(c2, sel("new")); send(o2, sel("autorelease"));
    id o3 = send(c3, sel("new")); send(o3, sel("autorelease"));
    id ox = send(cx, sel("new")); send(ox, sel("autorelease"));
    send(inner, sel("drain"));
    TEST_ASSERT(strcmp(g_mrc_log, "23x") == 0); /* FIFO within inner pool; x's dealloc ran */
    TEST_ASSERT_INT_EQ(g_mrc_y_deallocs, 0);    /* y was autoreleased into outer pool, still alive */
    send(outer, sel("drain"));
    TEST_ASSERT(strcmp(g_mrc_log, "23x1y") == 0); /* outer pool: o1 first, then y */
    TEST_ASSERT_INT_EQ(g_mrc_y_deallocs, 1);
}
static void test_immortal_class_objects(void) {
    oop_runtime_init();
    TEST_ASSERT_PTR_EQ(send(Object, sel("retain")), Object);
    TEST_ASSERT_PTR_EQ(send(Object, sel("release")), nil);
    TEST_ASSERT_PTR_EQ(send(Object, sel("class")), Object);
    TEST_ASSERT_PTR_EQ(send(Object, sel("retain")), Object);
}
static void test_abort_abstract_alloc(void) { oop_runtime_init(); (void)send(Value, sel("alloc")); }
static void test_abort_internal_alloc(void) { oop_runtime_init(); (void)send(Null, sel("alloc")); }
static void test_abort_autorelease_without_pool(void) {
    oop_runtime_init();
    id o = send(Object, sel("new"));
    (void)send(o, sel("autorelease"));
}
static void test_abort_pool_retain(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    (void)send(pool, sel("retain"));
}
static void test_abort_dealloc_immortal(void) { oop_runtime_init(); (void)send((id)Object, sel("dealloc")); }

void oop_register_object_mrc_tests(void) {
    oop_test_add("alloc_init_class_and_superclass", test_alloc_init_class_and_superclass, 0);
    oop_test_add("refcount_and_custom_dealloc", test_refcount_and_custom_dealloc, 0);
    oop_test_add("add_replace_method_after_finalize_with_live_instance", test_add_replace_method_after_finalize_with_live_instance, 0);
    oop_test_add("autorelease_pool_basic", test_autorelease_pool_basic, 0);
    oop_test_add("nested_pools_fifo_and_dealloc_autorelease", test_nested_pools_fifo_and_dealloc_autorelease, 0);
    oop_test_add("immortal_class_objects", test_immortal_class_objects, 0);
    oop_test_add("abort_abstract_alloc", test_abort_abstract_alloc, 1);
    oop_test_add("abort_internal_alloc", test_abort_internal_alloc, 1);
    oop_test_add("abort_autorelease_without_pool", test_abort_autorelease_without_pool, 1);
    oop_test_add("abort_pool_retain", test_abort_pool_retain, 1);
    oop_test_add("abort_dealloc_immortal", test_abort_dealloc_immortal, 1);
}
```

- [ ] **Step 2: 运行测试确认失败**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 编译链接通过，但运行测试时因 Object 方法尚未安装而以 “unrecognized selector "alloc"” 中止（失败）；加入实现后转绿。

- [ ] **Step 3: 实现 `src/object.c`（本任务部分）**

- `oop_alloc_raw(cls)`：`calloc(1, cls->instance_size)`；OOM `oop_fatal`；`base.isa = cls; refcount = 1; flags = 0; weak_targets = NULL`；返回对象。
- `alloc` IMP：`self` 必须是类对象；若 `self` 的 `class_flags` 含 `METACLASS`/`ABSTRACT`/`INTERNAL` → `oop_fatal`（报类名与原因）；未 `FINALIZED` 则 `class_finalize(self)`；返回 `oop_alloc_raw(self)`。`new` IMP：`send(self, sel("alloc"))` 后 `send(obj, sel("init"))` 并返回结果。
- `oop_retain_raw` / `oop_release_raw`：按设计 6.6.1；`oop_release_raw` 减到 0 时置 0，调用内部 `oop_zero_weak_targets(self)`（本任务为空操作/遍历空链），然后 `send(self, sel("dealloc"))`，返回后不再访问 `self`。
- Object 方法：`-init` 返回 self；`-dealloc` 若 `flags & IMMORTAL` → `oop_fatal`，否则 `free(self)` 返回 nil（Task 8 在此前加字段清理）；`-retain` 调 `oop_retain_raw` 返回 self；`-release` 调 `oop_release_raw` 返回 nil；`-autorelease` 调 `oop_autorelease_add` 返回 self；`-class` 返回 `object_getClass(self)`；`-superclass` 返回 `class_getSuperclass(object_getClass(self))`。
- ObjectMeta 类方法：`+class` 返回 self；`+superclass` 返回 `class_getSuperclass(self)`（`+alloc`/`+new` 也已在此安装）。
- 内部 `oop_object_install()`：用 `class_addMethod` 安装上述方法（`+` 方法装到 `object_getClass(Object)` 即 `ObjectMeta` 上；`-` 方法装到 `Object` 上），`OOP_OWNERSHIP_AUTO`；`alloc`/`new` 自动推导为 +1。

- [ ] **Step 4: 实现 `src/autorelease_pool.c` 并接入运行时**

- 全局 `static struct oop_autorelease_pool *g_pool_top;`；`oop_autorelease_add`：nil 或永生直接返回；`oop_is_kind_of(obj, AutoreleasePool)` → `oop_fatal`；`g_pool_top == NULL` → `oop_fatal("autorelease without an active pool")`；追加到 `objects`（容量不足翻倍，初始 8）。
- `oop_autorelease_return(obj)`：`oop_autorelease_add(obj); return obj;`。
- 安装 `AutoreleasePool` 方法（类已由 runtime 建好，本任务设置 `instance_size = sizeof(struct oop_autorelease_pool)` 后 `oop_finalize_builtin(AutoreleasePool)`）：`init`（active 已为 1 则终止；设 `previous = (id)g_pool_top`、`active = 1`、`g_pool_top = self`、返回 self）、`drain`（按设计 6.6.4 六步：校验栈顶/active → 弹栈 `active = 0` → 从 0 到 count-1 逐个 `oop_release_raw` → `free(objects)` 并清空 → `oop_release_raw(self)` → 返回 nil）、`retain`/`release`/`autorelease`（`oop_fatal`）、`dealloc`（active 为 1 则终止；`free(objects)`；`return sendSuper(self, _cmd, sel("dealloc"));`）。
- 在 `oop_runtime_init` 的内置类创建之后调用两个 install 函数。

- [ ] **Step 5: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部 PASS。

---

### Task 4: 装箱拆箱、Number、Object 的比较/哈希/内省方法

**Files:**
- Modify: `src/oop_internal.h`, `src/runtime.c`（init 调用安装函数；`oop_hash_u64`、`oop_is_kind_of`）, `src/object.c`（追加 Object 方法）, `CMakeLists.txt`, `tests/test_main.c`
- Create: `src/boxing.c`, `src/number.c`, `tests/test_number.c`, `tests/test_object_ops.c`

**Interfaces:**
- Consumes: Task 3 的 `oop_alloc_raw`、`oop_autorelease_return`、Object 安装。
- Produces（公开）：全部 `box_bool/box_short/box_ushort/box_int/box_uint/box_long/box_ulong/box_llong/box_ullong/box_float/box_double` 与对应 `unbox_*`。
- Produces（内部）：`struct oop_number { struct oop_object base; int kind; union { long long s; unsigned long long u; double d; } value; };` 常量 `OOP_NUMBER_SIGNED|UNSIGNED|DOUBLE`；`uint64_t oop_hash_u64(uint64_t x)`（runtime.c）；`int oop_is_kind_of(id obj, Class cls)`（runtime.c，nil 安全）；`size_t oop_number_to_index(id n)`（boxing.c：非 Number 或不是 `[0, SIZE_MAX]` 内整数则 `oop_fatal`，否则返回索引）；`void oop_number_install(void)`。
- 新增 Object 方法：`isEqual:`、`hash`、`retainCount`、`isKindOf:`、`isMemberOf:`、`respondsToSelector:`、`copy`（默认终止）。

- [ ] **Step 1: 写失败测试 `tests/test_number.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <limits.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static int num_eq(id a, id b) { return unbox_bool(send(a, sel("isEqual:"), b)); }
static unsigned long long num_hash(id a) { return unbox_ullong(send(a, sel("hash"))); }

static void test_integer_boxes_roundtrip(void) {
    oop_runtime_init();
    TEST_ASSERT_INT_EQ(unbox_int(box_int(-42)), -42);
    TEST_ASSERT_INT_EQ(unbox_short(box_short(-7)), -7);
    TEST_ASSERT_INT_EQ(unbox_ushort(box_ushort(65535)), 65535);
    TEST_ASSERT_INT_EQ(unbox_uint(box_uint(4000000000u)), 4000000000u);
    TEST_ASSERT_INT_EQ(unbox_long(box_long(-123456L)), -123456L);
    TEST_ASSERT(unbox_ulong(box_ulong(ULONG_MAX)) == ULONG_MAX);
    TEST_ASSERT(unbox_llong(box_llong(LLONG_MIN)) == LLONG_MIN);
    TEST_ASSERT(unbox_ullong(box_ullong(ULLONG_MAX)) == ULLONG_MAX);
    TEST_ASSERT(unbox_bool(box_bool(true)) == true);
    TEST_ASSERT(unbox_bool(box_bool(false)) == false);
}
static void test_float_and_conversions(void) {
    oop_runtime_init();
    TEST_ASSERT(unbox_double(box_double(3.25)) == 3.25);
    TEST_ASSERT(unbox_float(box_float(1.5f)) == 1.5f);
    TEST_ASSERT(unbox_bool(box_double(0.0)) == false);
    TEST_ASSERT(unbox_bool(box_double(2.5)) == true);
    TEST_ASSERT(unbox_double(box_bool(true)) == 1.0);
    TEST_ASSERT_INT_EQ(unbox_int(box_uint(0xFFFFFFFFu)), -1);
    TEST_ASSERT_INT_EQ(unbox_int(box_double(1e30)), INT_MAX);
    TEST_ASSERT_INT_EQ(unbox_int(box_double(-1e30)), INT_MIN);
    TEST_ASSERT(unbox_uint(box_double(-5.0)) == 0u);
    TEST_ASSERT(unbox_ullong(box_double(-5.0)) == 0ULL);
    TEST_ASSERT(unbox_ullong(box_double(1e30)) == ULLONG_MAX);
    TEST_ASSERT_INT_EQ(unbox_int(box_double(3.9)), 3);
    TEST_ASSERT_INT_EQ(unbox_int(box_double(-3.9)), -3);
    volatile double z = 0.0; double nan = z / z;
    TEST_ASSERT_INT_EQ(unbox_int(box_double(nan)), 0);
    TEST_ASSERT(unbox_ullong(box_llong(-1)) == ULLONG_MAX);
    TEST_ASSERT(unbox_llong(box_ullong(ULLONG_MAX)) == -1);
}
static void test_number_equality_and_hash(void) {
    oop_runtime_init();
    id pool = make_pool();
    TEST_ASSERT(num_eq(box_int(1), box_double(1.0)));
    TEST_ASSERT_INT_EQ(num_hash(box_int(1)), num_hash(box_double(1.0)));
    TEST_ASSERT(!num_eq(box_int(1), box_double(1.5)));
    TEST_ASSERT(!num_eq(box_llong(9007199254740993LL), box_double(9007199254740992.0)));
    TEST_ASSERT(!num_eq(box_ullong(ULLONG_MAX), box_llong(-1)));
    TEST_ASSERT(num_eq(box_double(-0.0), box_int(0)));
    TEST_ASSERT_INT_EQ(num_hash(box_double(-0.0)), num_hash(box_int(0)));
    TEST_ASSERT(num_eq(box_ullong(9223372036854775808ULL), box_double(9223372036854775808.0)));
    TEST_ASSERT_INT_EQ(num_hash(box_ullong(9223372036854775808ULL)), num_hash(box_double(9223372036854775808.0)));
    volatile double z = 0.0; double nan = z / z; id n = box_double(nan);
    TEST_ASSERT(!num_eq(n, n));
    TEST_ASSERT(!num_eq(box_int(1), nil));
    send(pool, sel("drain"));
}
static void test_number_copy_returns_same_retained(void) {
    oop_runtime_init();
    id n = box_int(7);
    id c = send(n, sel("copy"));
    TEST_ASSERT_PTR_EQ(c, n);
    send(n, sel("release"));
    send(c, sel("release"));
}
static void test_abort_unbox_wrong_type(void) { oop_runtime_init(); (void)unbox_int((id)Object); }

void oop_register_number_tests(void) {
    oop_test_add("integer_boxes_roundtrip", test_integer_boxes_roundtrip, 0);
    oop_test_add("float_and_conversions", test_float_and_conversions, 0);
    oop_test_add("number_equality_and_hash", test_number_equality_and_hash, 0);
    oop_test_add("number_copy_returns_same_retained", test_number_copy_returns_same_retained, 0);
    oop_test_add("abort_unbox_wrong_type", test_abort_unbox_wrong_type, 1);
}
```

- [ ] **Step 2: 写失败测试 `tests/test_object_ops.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <limits.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }

static void test_object_default_methods(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class k = class_create("T4Obj", Object);
    id o = send(k, sel("new")); id o2 = send(k, sel("new"));
    TEST_ASSERT(unbox_bool(send(o, sel("isEqual:"), o)));
    TEST_ASSERT(!unbox_bool(send(o, sel("isEqual:"), o2)));
    TEST_ASSERT(!unbox_bool(send(o, sel("isEqual:"), nil)));
    TEST_ASSERT(unbox_bool(send(o, sel("isKindOf:"), k)));
    TEST_ASSERT(unbox_bool(send(o, sel("isKindOf:"), Object)));
    TEST_ASSERT(!unbox_bool(send(o, sel("isKindOf:"), String)));
    TEST_ASSERT(!unbox_bool(send(o, sel("isKindOf:"), nil)));
    TEST_ASSERT(unbox_bool(send(o, sel("isMemberOf:"), k)));
    TEST_ASSERT(!unbox_bool(send(o, sel("isMemberOf:"), Object)));
    TEST_ASSERT(unbox_bool(send(o, sel("respondsToSelector:"), sel("isEqual:"))));
    TEST_ASSERT(!unbox_bool(send(o, sel("respondsToSelector:"), sel("byteAt:"))));
    TEST_ASSERT(unbox_ullong(send(o, sel("retainCount"))) == 1);
    send(o, sel("retain"));
    TEST_ASSERT(unbox_ullong(send(o, sel("retainCount"))) == 2);
    send(o, sel("release"));
    TEST_ASSERT(unbox_ullong(send(o, sel("hash"))) == unbox_ullong(send(o, sel("hash"))));
    TEST_ASSERT(unbox_ullong(send(Object, sel("retainCount"))) == ULLONG_MAX);
    send(o2, sel("release")); send(o, sel("release")); send(pool, sel("drain"));
}
static void test_abort_object_copy_default(void) {
    oop_runtime_init();
    Class k = class_create("T4CopyBad", Object);
    id o = send(k, sel("new"));
    (void)send(o, sel("copy"));
}

void oop_register_object_ops_tests(void) {
    oop_test_add("object_default_methods", test_object_default_methods, 0);
    oop_test_add("abort_object_copy_default", test_abort_object_copy_default, 1);
}
```

- [ ] **Step 3: 运行测试确认失败**

Run: `cmake --build build` → 链接失败（`box_*`/`unbox_*` 等未定义）。确认测试已加入 CMake 与 `test_main.c`。

- [ ] **Step 4: 实现 `src/boxing.c`、`src/number.c` 与 Object 追加方法**

- `runtime.c`：加 `oop_hash_u64`（如 splitmix64 终混：`x += 0x9e3779b97f4a7c15; x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9; x = (x ^ (x >> 27)) * 0x94d049bb133111eb; return x ^ (x >> 31);`）；`oop_is_kind_of` 沿 `object_getClass(obj)` 的 `superclass` 链比较；`oop_runtime_init` 在 Object/Pool 安装之后调用 `oop_number_install()`。
- `boxing.c`：`box_*` 先 `oop_ensure_init()`，用 `oop_alloc_raw(Number)` 分配（`Number` 的 `instance_size` 由 installer 设好），按类型写 `kind` 与 `value`，返回 +1 对象；`box_float` 转 double 存，`box_bool` 存有符号 0/1。`unbox_*` 先校验 `oop_is_kind_of(n, Number)`（否则 `oop_fatal`），再按设计 6.8 的转换规则取值；内部实现思路：统一先得到三档源值，再转目标类型；整数间按目标位宽取模截断；double 转整数先判 NaN（得 0）、再钳到目标类型最小/最大值、范围内才强转（向零取整）；负数转无符号钳为 0；double 转 unsigned 上界用 `18446744073709551616.0`（2^64）判断，double 转 signed 用 `-9223372036854775808.0`（-2^63）与 `9223372036854775808.0`（2^63）判断。`oop_number_to_index`：校验 Number，按数学值判断是否为非负整数且不超过 `SIZE_MAX`，否则 `oop_fatal`。
- `number.c`：定义 `oop_number_install()`：`((struct oop_class *)Number)->instance_size = sizeof(struct oop_number);` 安装 `isEqual:`、`hash`、`copy`（`description` 留到 Task 7），然后 `oop_finalize_builtin(Number)`。`isEqual:` 按设计 6.8 的数学值规则（仅与 Number 比较；nil/非 Number 为假）；`hash` 与相等一致（整数值按 `oop_hash_u64((uint64_t)value)`；double 若为 0 归一到 0，若为整数值且在 `[-2^63, 2^63)` 转 signed 哈希，若在 `[0, 2^64)` 转 unsigned 哈希，否则按位模式混合；NaN 哈希任意）；两者结果都用 `oop_autorelease_return(box_bool/box_ullong(...))` 返回。`copy`：`oop_retain_raw(self); return self;`。
- `object.c` 的 `oop_object_install()` 追加安装：`isEqual:`（默认 `self == args[0]`，nil 为假）、`hash`（`oop_hash_u64((uintptr_t)self)`）、`retainCount`（永生返回 `ULLONG_MAX`，否则 `refcount`）、`isKindOf:`（参数 nil 返回假；非 nil 必须为类对象否则 `oop_fatal`；`oop_is_kind_of(self, args[0])`）、`isMemberOf:`（同上校验；`object_getClass(self) == args[0]`）、`respondsToSelector:`（参数必须为 SEL，nil 或非 Selector 终止；`oop_lookup_method(object_getClass(self), args[0]) != nil`）、`copy`（`oop_fatal("copy not supported by class ...")`）。返回布尔/数值的方法一律 `oop_autorelease_return(box_bool(...)/box_ullong(...))`。

- [ ] **Step 5: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部 PASS。

---

### Task 5: Pointer 与 Null

**Files:**
- Modify: `src/oop_internal.h`, `src/runtime.c`, `src/boxing.c`, `CMakeLists.txt`, `tests/test_main.c`
- Create: `src/pointer.c`, `src/null.c`, `tests/test_pointer_null.c`

**Interfaces:**
- Consumes: Task 4 的 `box_*`/`unbox_*` 模式、`oop_is_kind_of`、`oop_hash_u64`。
- Produces（公开）：`id box_ptr(void *p)`、`void *unbox_ptr(id p)`、`id null_object(void)`；`Null` 类方法 `+null`。
- Produces（内部）：`struct oop_pointer { struct oop_object base; void *value; };`、`void oop_pointer_install(void)`、`void oop_null_install(void)`；`oop_runtime_init` 在 Number 安装之后调用二者。

- [ ] **Step 1: 写失败测试 `tests/test_pointer_null.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <limits.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }

static void test_pointer_box_equality_hash_copy(void) {
    oop_runtime_init();
    id pool = make_pool();
    int x = 0, y = 0;
    id p1 = box_ptr(&x); id p2 = box_ptr(&x); id p3 = box_ptr(&y); id pn = box_ptr(NULL);
    TEST_ASSERT(pn != nil);
    TEST_ASSERT_PTR_EQ(unbox_ptr(p1), &x);
    TEST_ASSERT_PTR_EQ(unbox_ptr(pn), NULL);
    TEST_ASSERT(unbox_bool(send(p1, sel("isEqual:"), p2)));
    TEST_ASSERT(!unbox_bool(send(p1, sel("isEqual:"), p3)));
    TEST_ASSERT(!unbox_bool(send(p1, sel("isEqual:"), nil)));
    TEST_ASSERT(!unbox_bool(send(p1, sel("isEqual:"), box_int(1))));
    TEST_ASSERT(unbox_bool(send(p1, sel("isKindOf:"), Value)));
    TEST_ASSERT(unbox_ullong(send(p1, sel("hash"))) == unbox_ullong(send(p2, sel("hash"))));
    id c = send(p1, sel("copy"));
    TEST_ASSERT_PTR_EQ(c, p1);
    send(p1, sel("release")); send(c, sel("release"));
    send(p2, sel("release")); send(p3, sel("release")); send(pn, sel("release"));
    send(pool, sel("drain"));
}
static void test_null_singleton(void) {
    oop_runtime_init();
    id pool = make_pool();
    id n1 = null_object(); id n2 = send(Null, sel("null"));
    TEST_ASSERT(n1 != nil);
    TEST_ASSERT_PTR_EQ(n1, n2);
    TEST_ASSERT_PTR_EQ(send(n1, sel("class")), Null);
    TEST_ASSERT(unbox_bool(send(n1, sel("isEqual:"), n2)));
    TEST_ASSERT(!unbox_bool(send(n1, sel("isEqual:"), nil)));
    TEST_ASSERT(!unbox_bool(send(n1, sel("isEqual:"), Object)));
    TEST_ASSERT(unbox_ullong(send(n1, sel("hash"))) == unbox_ullong(send(n2, sel("hash"))));
    TEST_ASSERT_PTR_EQ(send(n1, sel("copy")), n1);
    TEST_ASSERT_PTR_EQ(send(n1, sel("retain")), n1);
    TEST_ASSERT_PTR_EQ(send(n1, sel("release")), nil);
    TEST_ASSERT(unbox_ullong(send(n1, sel("retainCount"))) == ULLONG_MAX);
    send(pool, sel("drain"));
}
static void test_abort_unbox_ptr_wrong_type(void) { oop_runtime_init(); (void)unbox_ptr((id)Object); }

void oop_register_pointer_null_tests(void) {
    oop_test_add("pointer_box_equality_hash_copy", test_pointer_box_equality_hash_copy, 0);
    oop_test_add("null_singleton", test_null_singleton, 0);
    oop_test_add("abort_unbox_ptr_wrong_type", test_abort_unbox_ptr_wrong_type, 1);
}
```

- [ ] **Step 2: 运行测试确认失败**

Run: `cmake --build build` → 链接失败（`box_ptr`/`null_object` 等未定义）。确认新测试已加入构建与 `test_main.c`。

- [ ] **Step 3: 实现**

- `boxing.c` 追加：`box_ptr(p)`（`oop_alloc_raw(Pointer)`，写 `value`，返回 +1）；`unbox_ptr(p)`（校验 `oop_is_kind_of(p, Pointer)`，否则终止；返回 `value`）。
- `pointer.c`：`oop_pointer_install()` 设 `instance_size = sizeof(struct oop_pointer)`，安装 `isEqual:`（仅与 Pointer 比较地址；nil/非 Pointer 为假）、`hash`（`oop_hash_u64((uintptr_t)value)`）、`copy`（retain 后返回 self），然后 `oop_finalize_builtin(Pointer)`（`description` 留到 Task 7）。
- `null.c`：`static id g_null;`；`oop_null_install()` 设 `instance_size = sizeof(struct oop_object)`，安装实例方法 `isEqual:`（仅 `args[0] == self` 为真）、`hash`（固定常数如 `oop_hash_u64(0x4e554c4cULL)`）、`copy`（直接返回 self，不加计数）；用 `class_addClassMethod(Null, sel("null"), ...)` 安装类方法 `+null` 返回单例；用 `calloc` 分配单例，设 `isa = Null`、`flags = IMMORTAL`、`weak_targets = NULL`；`oop_finalize_builtin(Null)`。`null_object()` 先 `oop_ensure_init()` 再返回单例。
- `runtime.c` 的 `oop_runtime_init` 在 `oop_number_install()` 后调用 `oop_pointer_install()`、`oop_null_install()`。

- [ ] **Step 4: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部 PASS。

---

### Task 6: String

**Files:**
- Modify: `src/oop_internal.h`, `src/runtime.c`, `CMakeLists.txt`, `tests/test_main.c`
- Create: `src/string.c`, `tests/test_string.c`

**Interfaces:**
- Consumes: `oop_alloc_raw`、`oop_retain_raw`/`oop_release_raw`、`box_*`/`unbox_*`、`oop_autorelease_return`、`oop_number_to_index`。
- Produces（公开）：`id string_from_cstr(const char *s)`、`id string_from_bytes(const char *bytes, size_t len)`、`const char *string_cstr(id s)`；String 实例方法 `init`、`length`、`byteAt:`、`appendString:`、`isEqual:`、`hash`、`description`、`copy`、`dealloc`。
- Produces（内部）：`struct oop_string { struct oop_object base; char *bytes; size_t length; size_t capacity; };`、`void oop_string_install(void)`；`oop_runtime_init` 在 Null 安装之后调用它。

- [ ] **Step 1: 写失败测试 `tests/test_string.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static unsigned long long str_len(id s) { return unbox_ullong(send(s, sel("length"))); }
static long long byte_at(id s, int i) {
    id idx = box_int(i); id r = send(s, sel("byteAt:"), idx);
    long long v = unbox_int(r); send(idx, sel("release")); return v;
}
static int str_eq(id a, id b) { return unbox_bool(send(a, sel("isEqual:"), b)); }
static unsigned long long str_hash(id s) { return unbox_ullong(send(s, sel("hash"))); }

static void test_string_create_length_bytes(void) {
    oop_runtime_init();
    id pool = make_pool();
    id s = string_from_cstr("hello");
    TEST_ASSERT_INT_EQ(str_len(s), 5);
    TEST_ASSERT(strcmp(string_cstr(s), "hello") == 0);
    id empty = send(String, sel("new"));
    TEST_ASSERT_INT_EQ(str_len(empty), 0);
    TEST_ASSERT(strcmp(string_cstr(empty), "") == 0);
    id raw = string_from_bytes("a\0b", 3);
    TEST_ASSERT_INT_EQ(str_len(raw), 3);
    TEST_ASSERT_INT_EQ(byte_at(raw, 0), 'a');
    TEST_ASSERT_INT_EQ(byte_at(raw, 1), 0);
    TEST_ASSERT_INT_EQ(byte_at(raw, 2), 'b');
    TEST_ASSERT(strcmp(string_cstr(raw), "a") == 0);
    id cn = string_from_cstr("\xE4\xBD\xA0\xE5\xA5\xBD"); /* 你好 UTF-8 */
    TEST_ASSERT_INT_EQ(str_len(cn), 6);
    TEST_ASSERT_INT_EQ(byte_at(cn, 0), 0xE4);
    TEST_ASSERT_INT_EQ(byte_at(cn, 5), 0xBD);
    send(s, sel("release")); send(empty, sel("release")); send(raw, sel("release")); send(cn, sel("release"));
    send(pool, sel("drain"));
}
static void test_string_append_growth_and_self_append(void) {
    oop_runtime_init();
    id pool = make_pool();
    id s = string_from_cstr("ab"); id t = string_from_cstr("cd");
    send(s, sel("appendString:"), t);
    TEST_ASSERT(strcmp(string_cstr(s), "abcd") == 0);
    send(t, sel("release"));
    id digits = string_from_cstr("0123456789");
    for (int i = 0; i < 3; i++) send(digits, sel("appendString:"), digits); /* self append + realloc */
    TEST_ASSERT_INT_EQ(str_len(digits), 80);
    id expected = string_from_cstr("01234567890123456789012345678901234567890123456789012345678901234567890123456789");
    TEST_ASSERT(str_eq(digits, expected));
    TEST_ASSERT(str_hash(digits) == str_hash(expected));
    send(digits, sel("release")); send(expected, sel("release")); send(s, sel("release"));
    send(pool, sel("drain"));
}
static void test_string_equality_hash_copy(void) {
    oop_runtime_init();
    id pool = make_pool();
    id a = string_from_cstr("abc"); id b = string_from_cstr("abc"); id c = string_from_cstr("abd");
    TEST_ASSERT(str_eq(a, b)); TEST_ASSERT(!str_eq(a, c));
    TEST_ASSERT(str_hash(a) == str_hash(b)); TEST_ASSERT(str_hash(a) != str_hash(c));
    TEST_ASSERT(!str_eq(a, box_int(1))); TEST_ASSERT(!str_eq(a, nil));
    id copy = send(a, sel("copy")); /* +1 */
    TEST_ASSERT(copy != a); TEST_ASSERT(str_eq(copy, a));
    send(a, sel("appendString:"), c); /* a becomes "abcabd" */
    TEST_ASSERT(strcmp(string_cstr(a), "abcabd") == 0);
    TEST_ASSERT(strcmp(string_cstr(copy), "abc") == 0);
    send(copy, sel("release")); send(a, sel("release")); send(b, sel("release")); send(c, sel("release"));
    send(pool, sel("drain"));
}
static void test_abort_string_append_nil(void) {
    oop_runtime_init();
    id s = string_from_cstr("x");
    (void)send(s, sel("appendString:"), nil);
}
static void test_abort_string_cstr_wrong_type(void) { oop_runtime_init(); (void)string_cstr((id)Object); }

void oop_register_string_tests(void) {
    oop_test_add("string_create_length_bytes", test_string_create_length_bytes, 0);
    oop_test_add("string_append_growth_and_self_append", test_string_append_growth_and_self_append, 0);
    oop_test_add("string_equality_hash_copy", test_string_equality_hash_copy, 0);
    oop_test_add("abort_string_append_nil", test_abort_string_append_nil, 1);
    oop_test_add("abort_string_cstr_wrong_type", test_abort_string_cstr_wrong_type, 1);
}
```

- [ ] **Step 2: 运行测试确认失败**

Run: `cmake --build build` → 链接失败（String 构造/方法未实现）。确认新测试已加入构建与 `test_main.c`。

- [ ] **Step 3: 实现 `src/string.c` 与索引辅助**

- 使用 Task 4 的 `oop_number_to_index`（校验 Number；按数学值必须为非负整数且不超过 `SIZE_MAX`，否则 `oop_fatal`）校验 `byteAt:` 的索引参数。
- `string_from_cstr`：`oop_ensure_init`；nil 参数终止；`strlen` 后转 `string_from_bytes`。`string_from_bytes`：nil 且 len>0 终止；`oop_alloc_raw(String)`；分配 `len + 1` 字节，`memcpy`（len 为 0 时可不读 `bytes`），末尾写 `'\0'`；`length = len; capacity = len + 1`。
- `string_cstr`：校验 `oop_is_kind_of(s, String)`；返回 `((struct oop_string *)s)->bytes`（永不为 NULL）。
- 内部静态 `reserve(s, need)`：`capacity` 不足时翻倍到 `>= need`，`realloc`，OOM 终止；始终维持 `bytes[length] == '\0'`。`init` 重写：分配初始容量（如 16）并置空串，返回 self（若 `bytes` 已非空先释放再重置，防止重复 init 泄漏）。`appendString:`：参数必须是 String（非 nil）；`src = other->bytes; add = other->length;` 调 `reserve(self, self->length + add + 1)` 后再 `memcpy(self->bytes + self->length, src, add)`——当 `other == self` 时 `src` 必须在 `reserve` 之后重新取 `self->bytes`（否则 realloc 后源指针失效），且目标区间 `[len, 2len)` 与源 `[0, len)` 不重叠；更新 `length` 并补 `'\0'`；返回 nil。
- `length` / `byteAt:`：`length` 返回 `oop_autorelease_return(box_ullong(length))`；`byteAt:` 用 `oop_number_to_index(args[0])`，`>= length` 终止，返回 `oop_autorelease_return(box_int((unsigned char)bytes[idx]))`。
- `isEqual:`：参数必须为 String 且非 nil（否则返回假，不终止——nil/非 String 为假）；长度相等且 `memcmp == 0` 为真；返回 autoreleased `box_bool`。`hash`：FNV-1a 64（offset `1469598103934665603ULL`，prime `1099511628211ULL`），返回 autoreleased `box_ullong`。
- `description` 返回 self（借出）；`copy` 返回 `string_from_bytes(bytes, length)`（+1 新副本）；`dealloc`：`free(bytes)`，`return sendSuper(self, _cmd, sel("dealloc"));`。
- `oop_string_install()`：设 `instance_size = sizeof(struct oop_string)`；安装所有方法（`init` 是覆盖 Object 的同名方法，装到 String 自身方法表）；`oop_finalize_builtin(String)`；`oop_runtime_init` 中调用。

- [ ] **Step 4: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部 PASS。

---

### Task 7: `description` 方法与 Value 必须实现检查

**Files:**
- Modify: `src/runtime.c`（必须实现检查、Value 清单、init）, `src/object.c`, `src/number.c`, `src/pointer.c`, `src/null.c`, `CMakeLists.txt`, `tests/test_main.c`
- Create: `tests/test_abstract_values.c`

**Interfaces:**
- Consumes: 各内置类的 `install` 函数、selector 驻留。
- Produces（内部）：`void oop_check_required(Class cls)`（runtime.c）；`oop_finalize_builtin` 与 `class_finalize` 都在标记 `FINALIZED` 前调用它。`Value->required_selectors` 为静态 `SEL[5]`：`isEqual:`、`hash`、`copy`、`description`、`NULL`。
- 新增方法：`Object`/`Number`/`Pointer`/`Null` 的实例方法 `description`。

- [ ] **Step 1: 写失败测试 `tests/test_abstract_values.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static const char *desc_cstr(id obj) { return string_cstr(send(obj, sel("description"))); }
static id dummy_self(id self, Method _cmd, const id *args, size_t argc) { (void)_cmd; (void)args; (void)argc; return self; }

static void test_descriptions(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class thing = class_create("T7Thing", Object);
    id o = send(thing, sel("new"));
    const char *od = desc_cstr(o);
    TEST_ASSERT(strstr(od, "T7Thing") != NULL);
    send(o, sel("release"));
    id n = box_int(-42); TEST_ASSERT(strcmp(desc_cstr(n), "-42") == 0); send(n, sel("release"));
    n = box_double(1.5); TEST_ASSERT(strcmp(desc_cstr(n), "1.5") == 0); send(n, sel("release"));
    n = box_ullong(ULLONG_MAX); TEST_ASSERT(strcmp(desc_cstr(n), "18446744073709551615") == 0); send(n, sel("release"));
    id p = box_ptr((void *)(uintptr_t)0x1234); TEST_ASSERT(strcmp(desc_cstr(p), "0x1234") == 0); send(p, sel("release"));
    p = box_ptr(NULL); TEST_ASSERT(strcmp(desc_cstr(p), "0x0") == 0); send(p, sel("release"));
    TEST_ASSERT(strcmp(desc_cstr(null_object()), "<Null>") == 0);
    send(pool, sel("drain"));
}
static void test_value_required_selectors_pass(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class good = class_create("T7GoodValue", Value);
    class_addMethod(good, sel("isEqual:"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(good, sel("hash"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(good, sel("copy"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(good, sel("description"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_finalize(good);
    TEST_ASSERT(class_isFinalized(good));
    id v = send(good, sel("new"));
    TEST_ASSERT(v != nil);
    TEST_ASSERT_PTR_EQ(send(v, sel("class")), good);
    send(v, sel("release"));
    id n = box_int(1);
    TEST_ASSERT_INT_EQ(unbox_bool(send(n, sel("isKindOf:"), Value)), 1);
    send(n, sel("release"));
    send(pool, sel("drain"));
}
static void test_abort_value_missing_description(void) {
    oop_runtime_init();
    Class bad = class_create("T7BadValue", Value);
    class_addMethod(bad, sel("isEqual:"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(bad, sel("hash"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_addMethod(bad, sel("copy"), dummy_self, OOP_OWNERSHIP_AUTO);
    class_finalize(bad);
}

void oop_register_abstract_values_tests(void) {
    oop_test_add("descriptions", test_descriptions, 0);
    oop_test_add("value_required_selectors_pass", test_value_required_selectors_pass, 0);
    oop_test_add("abort_value_missing_description", test_abort_value_missing_description, 1);
}
```

- [ ] **Step 2: 运行测试确认失败**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: `descriptions` 找不到 `description` 选择器而终止；缺 description 的 BadValue 反而不中止（没有检查）。确认测试已注册。

- [ ] **Step 3: 实现**

- `runtime.c`：`oop_check_required(cls)` 按设计 6.2 实现——对 `cls` 的每个 `ABSTRACT` 祖先 `A`，遍历 `A->required_selectors`，每个选择器必须在 `cls` 到 `A`（不含 `A`）之间某类的自身方法表中找到，否则 `oop_fatal`（消息含类名与缺失选择器名）。`oop_finalize_builtin` 与 `class_finalize` 在置 `FINALIZED` 前调用它。
- `oop_runtime_init`：在创建完内置类之后、调用任何安装函数之前，为 `Value` 分配永久 `SEL[5]` 并填入 `sel("isEqual:")`、`sel("hash")`、`sel("copy")`、`sel("description")`、`NULL`，赋给 `Value->required_selectors`。
- 在 `number.c` 的 installer 中在 `oop_finalize_builtin(Number)` 之前追加安装 `description`（用 `snprintf`：SIGNED `"%lld"`、UNSIGNED `"%llu"`、DOUBLE `"%.17g"`，再 `oop_autorelease_return(string_from_cstr(buf))`）。`Pointer`、`Null` 的 installer 同样在定型前追加 `description`（Pointer `"0x%llx"` 强转 `uintptr_t`；Null `"<Null>"`）。
- `object.c` 的 `oop_object_install()` 追加 `Object` 的 `description`：`char buf[128]; snprintf(buf, sizeof buf, "<%s: 0x%llx>", class_getName(object_getClass(self)), (unsigned long long)(uintptr_t)self); return oop_autorelease_return(string_from_cstr(buf));`。

- [ ] **Step 4: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部 PASS（Number/Pointer 定型时四项必须选择器均已安装）。

---

### Task 8: Property 存储、strong/copy/assign、布局与自动清理

**Files:**
- Modify: `src/oop_internal.h`, `src/runtime.c`, `src/object.c`, `CMakeLists.txt`, `tests/test_main.c`
- Create: `tests/test_property.c`

**Interfaces:**
- Consumes: MRC raw 函数、`send`、Object 方法、Number/String/Pointer/Null。
- Produces（公开）：`Property class_addProperty(Class, const char *, unsigned attrs)`、`Property class_getProperty(Class, const char *)`、`const char *property_getName(Property)`、`unsigned property_getAttributes(Property)`、`size_t property_getOffset(Property)`、`Method property_getGetter(Property)`、`Method property_getSetter(Property)`。
- Produces（内部）：`struct oop_property { struct oop_object base; char *name; unsigned attrs; size_t offset; Class owner; Method getter; Method setter; Property next; };`、`id oop_property_get_imp(id, Method, const id *, size_t)`、`id oop_property_set_imp(id, Method, const id *, size_t)`（object.c）。

- [ ] **Step 1: 写失败测试 `tests/test_property.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static int g_p8_deallocs;
static id p8_counting_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; g_p8_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static Class p8_tracked(const char *name) {
    Class c = class_create(name, Object);
    class_addMethod(c, sel("dealloc"), p8_counting_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}

static void test_property_strong_setter_and_autocleanup(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class holder = class_create("T8Holder1", Object);
    Property p = class_addProperty(holder, "value", OOP_PROP_STRONG);
    TEST_ASSERT(p != nil);
    TEST_ASSERT(strcmp(property_getName(p), "value") == 0);
    TEST_ASSERT_INT_EQ(property_getAttributes(p), OOP_PROP_STRONG);
    TEST_ASSERT_PTR_EQ(property_getGetter(p), class_getMethod(holder, sel("value")));
    TEST_ASSERT_PTR_EQ(property_getSetter(p), class_getMethod(holder, sel("setValue:")));
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getGetter(p)), 0);
    TEST_ASSERT_INT_EQ(method_returnsOwned(property_getSetter(p)), 0);
    TEST_ASSERT_PTR_EQ(object_getClass(property_getGetter(p)), MethodClass);
    TEST_ASSERT_PTR_EQ(object_getClass(p), PropertyClass);
    class_finalize(holder);
    TEST_ASSERT(property_getOffset(p) > 0);
    g_p8_deallocs = 0;
    Class tracked = p8_tracked("T8Tracked1");
    id h = send(holder, sel("new"));
    id t = send(tracked, sel("new"));
    send(h, sel("setValue:"), t);
    TEST_ASSERT_PTR_EQ(send(h, sel("value")), t);
    send(t, sel("release"));
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 0);
    id t2 = send(tracked, sel("new"));
    send(h, sel("setValue:"), t2);            /* replaces t: one dealloc */
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 1);
    send(h, sel("setValue:"), t2);            /* same pointer again: no-op */
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 1);
    send(t2, sel("release"));
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 1);
    send(h, sel("setValue:"), nil);           /* clear releases t2 */
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 2);
    TEST_ASSERT_PTR_EQ(send(h, sel("value")), nil);
    id t3 = send(tracked, sel("new"));
    send(h, sel("setValue:"), t3);
    send(t3, sel("release"));
    send(h, sel("release"));                  /* holder dealloc releases field */
    TEST_ASSERT_INT_EQ(g_p8_deallocs, 3);
    send(pool, sel("drain"));
}
static void test_property_copy_and_assign(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class k = class_create("T8Holder2", Object);
    class_addProperty(k, "name", OOP_PROP_COPY);
    class_addProperty(k, "tag", OOP_PROP_ASSIGN);
    id h = send(k, sel("new"));
    id s = string_from_cstr("abc");
    send(h, sel("setName:"), s);              /* setter copies */
    id bang = string_from_cstr("!");
    send(s, sel("appendString:"), bang);      /* caller mutates own string afterwards */
    send(bang, sel("release"));
    id got = send(h, sel("name"));
    TEST_ASSERT(got != s);
    TEST_ASSERT(strcmp(string_cstr(got), "abc") == 0);
    send(s, sel("release"));
    id n = box_int(5);
    send(h, sel("setTag:"), n);
    TEST_ASSERT(unbox_ullong(send(n, sel("retainCount"))) == 1); /* assign does not retain */
    send(h, sel("setTag:"), nil);
    send(n, sel("release"));
    send(h, sel("release"));
    send(pool, sel("drain"));
}
static void test_property_layout_inheritance_and_access(void) {
    oop_runtime_init();
    id pool = make_pool();
    Class base = class_create("T8Base", Object);
    Property a = class_addProperty(base, "a", OOP_PROP_STRONG);
    Property b = class_addProperty(base, "b", OOP_PROP_STRONG);
    Class child = class_create("T8Child", base);
    Property c = class_addProperty(child, "c", OOP_PROP_COPY);
    class_finalize(child);                     /* finalizes base first */
    TEST_ASSERT(class_isFinalized(base));
    TEST_ASSERT_INT_EQ(property_getOffset(b), property_getOffset(a) + (long long)sizeof(id));
    TEST_ASSERT_INT_EQ(property_getOffset(c), property_getOffset(b) + (long long)sizeof(id));
    TEST_ASSERT_INT_EQ(class_getInstanceSize(base), property_getOffset(b) + sizeof(id));
    TEST_ASSERT_INT_EQ(class_getInstanceSize(child), property_getOffset(c) + sizeof(id));
    TEST_ASSERT_PTR_EQ(class_getProperty(child, "a"), a);
    TEST_ASSERT_PTR_EQ(class_getProperty(child, "c"), c);
    TEST_ASSERT_PTR_EQ(class_getProperty(child, "missing"), nil);
    id h = send(child, sel("new"));
    id v = box_int(1); send(h, sel("setA:"), v); TEST_ASSERT_PTR_EQ(send(h, sel("a")), v); send(v, sel("release"));
    v = box_int(2); send(h, sel("setB:"), v); TEST_ASSERT_PTR_EQ(send(h, sel("b")), v); send(v, sel("release"));
    v = box_int(3); send(h, sel("setC:"), v); TEST_ASSERT_PTR_EQ(send(h, sel("c")), v); send(v, sel("release"));
    send(h, sel("release"));
    send(pool, sel("drain"));
}
static void test_property_auto_finalize_on_alloc(void) {
    oop_runtime_init();
    Class k = class_create("T8Auto", Object);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
    id h = send(k, sel("new"));
    TEST_ASSERT(class_isFinalized(k));
    id v = box_int(9);
    send(h, sel("setX:"), v);
    TEST_ASSERT_PTR_EQ(send(h, sel("x")), v);
    send(v, sel("release")); send(h, sel("release"));
}
/* abort children: add after finalize; duplicate/inherited duplicate; illegal attrs; getter/setter collision; after auto-finalize */
static void test_abort_property_after_finalize(void) {
    oop_runtime_init();
    Class k = class_create("T8BadAfter", Object);
    class_finalize(k);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
}
static void test_abort_property_duplicate(void) {
    oop_runtime_init();
    Class k = class_create("T8BadDup", Object);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
}
static void test_abort_property_bad_attrs(void) {
    oop_runtime_init();
    Class k = class_create("T8BadAttrs", Object);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG | OOP_PROP_WEAK);
}
static void test_abort_property_accessor_collision(void) {
    oop_runtime_init();
    Class k = class_create("T8BadCollision", Object);
    class_addMethod(k, sel("setX:"), p8_counting_dealloc, OOP_OWNERSHIP_AUTO);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
}
static void test_abort_property_after_auto_finalize(void) {
    oop_runtime_init();
    Class k = class_create("T8BadAuto", Object);
    (void)class_addProperty(k, "x", OOP_PROP_STRONG);
    id o = send(k, sel("new"));
    send(o, sel("release"));
    (void)class_addProperty(k, "y", OOP_PROP_STRONG);
}

void oop_register_property_tests(void) {
    oop_test_add("property_strong_setter_and_autocleanup", test_property_strong_setter_and_autocleanup, 0);
    oop_test_add("property_copy_and_assign", test_property_copy_and_assign, 0);
    oop_test_add("property_layout_inheritance_and_access", test_property_layout_inheritance_and_access, 0);
    oop_test_add("property_auto_finalize_on_alloc", test_property_auto_finalize_on_alloc, 0);
    oop_test_add("abort_property_after_finalize", test_abort_property_after_finalize, 1);
    oop_test_add("abort_property_duplicate", test_abort_property_duplicate, 1);
    oop_test_add("abort_property_bad_attrs", test_abort_property_bad_attrs, 1);
    oop_test_add("abort_property_accessor_collision", test_abort_property_accessor_collision, 1);
    oop_test_add("abort_property_after_auto_finalize", test_abort_property_after_auto_finalize, 1);
}
```

- [ ] **Step 2: 运行测试确认失败**

Run: `cmake --build build` → 链接失败（`class_addProperty` 等未定义）。确认测试已加入构建与 `test_main.c`。

- [ ] **Step 3: 实现 Property 运行时（`runtime.c`）**

- `class_addProperty`：`oop_ensure_init`；`cls` 必须是普通类对象（非元类、非元类对象），已 `FINALIZED` → 终止；名字合法性 `[a-z][A-Za-z0-9_]*`；`attrs` 必须恰好是四个位之一；沿 `cls` 及父类链查同名 Property，存在终止；生成 getter 名（名字本身）与 setter 名（`"set"` + 首字母大写 + 其余 + `":"`），若 `cls` 自身方法表已有任一选择器 → 终止；分配 `struct oop_property`（`isa = PropertyClass`、`IMMORTAL`、名字 `strdup`、`owner = cls`、`offset = 0`），追加到 `cls->properties` 链表尾；用内部建 Method 路径创建 getter/setter（`owner = cls`、`property = p`、`returns_owned` 显式 0、`IMP` 为下面两个通用访问器），分别赋给 `p->getter/p->setter`；返回 p。
- `class_finalize` 扩展：布局循环 `offset = superclass->instance_size`，按 `properties` 链表顺序设置 `p->offset = offset; offset += sizeof(id);`，最后 `cls->instance_size = offset`（必须在 `oop_check_required` 与置 `FINALIZED` 之前）。
- `class_getProperty`：沿类链按名字线性查找。`property_getName/Attributes/Getter/Setter` 校验 Property 实例；`property_getOffset` 在 `owner` 未 `FINALIZED` 时终止。

- [ ] **Step 4: 实现通用访问器与 dealloc 字段清理（`object.c`）**

- `oop_property_get_imp`：`Property p = ((struct oop_method *)_cmd)->property;` 定位 `slot = (id *)((char *)self + p->offset)`；`argc` 必须为 0；strong/copy/assign 返回 `*slot`；weak（Task 9 接入真实弱链接；本任务若遇 WEAK 直接终止或按未实现处理）。
- `oop_property_set_imp`：`argc == 1`，`newv = args[0]`；`old = *slot`；`newv == old` 直接返回 nil；按 `p->attrs`：STRONG → `oop_retain_raw(newv); *slot = newv; oop_release_raw(old);`；COPY → `id copied = send(newv, sel("copy")); *slot = copied; oop_release_raw(old);`（newv 为 nil 时 `send` 返回 nil）；ASSIGN → `*slot = newv;`；WEAK 留到 Task 9。返回 nil。
- `Object` 的 `-dealloc` 在 `free(self)` 前：对 `object_getClass(self)` 沿 `superclass` 链到 nil 的每个类，遍历其 `properties`：STRONG/COPY 取槽值、先把槽置 nil、`oop_release_raw(值)`；ASSIGN 置空；WEAK 留到 Task 9。最后 `free(self)`。
- 注意：`dealloc` 的类链遍历从接收者真实类开始，因此子类覆盖 dealloc 并调用 `super` 后，Object 的 dealloc 会清理整条链上所有 Property 字段。

- [ ] **Step 5: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部 PASS。

---

### Task 9: weak Property

**Files:**
- Modify: `src/oop_internal.h`, `src/object.c`, `CMakeLists.txt`, `tests/test_main.c`
- Create: `tests/test_weak.c`

**Interfaces:**
- Consumes: Task 8 的 Property 访问器、Object 的 release/dealloc。`struct oop_object.weak_targets`（Task 1 已存在，本任务启用）。
- Produces（内部）：`struct oop_weak_link { id target; struct oop_weak_link *prev; struct oop_weak_link *next; };`、`id oop_weak_load(id *slot)`、`void oop_weak_store(id *slot, id new_target)`（object.c）。

- [ ] **Step 1: 写失败测试 `tests/test_weak.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static int g_w9_deallocs;
static id w9_counting_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; g_w9_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static Class w9_tracked(const char *name) {
    Class c = class_create(name, Object);
    class_addMethod(c, sel("dealloc"), w9_counting_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}
static void test_weak_property_auto_nil_and_reassign(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_w9_deallocs = 0;
    Class holder = class_create("T9Holder1", Object);
    class_addProperty(holder, "target", OOP_PROP_WEAK);
    Class tracked = w9_tracked("T9Target1");
    id h = send(holder, sel("new"));
    id t1 = send(tracked, sel("new"));
    id t2 = send(tracked, sel("new"));
    send(h, sel("setTarget:"), t1);
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), t1);
    TEST_ASSERT(unbox_ullong(send(t1, sel("retainCount"))) == 1); /* weak does not retain */
    send(h, sel("setTarget:"), t1);          /* same target again: no-op */
    send(h, sel("setTarget:"), t2);          /* reassign */
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), t2);
    send(t1, sel("release"));                /* old target deallocs; weak slot already points to t2 */
    TEST_ASSERT_INT_EQ(g_w9_deallocs, 1);
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), t2);
    send(t2, sel("release"));
    TEST_ASSERT_INT_EQ(g_w9_deallocs, 2);
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), nil);
    send(h, sel("release"));
    send(pool, sel("drain"));
}
static void test_weak_holder_dealloc_unregisters(void) {
    oop_runtime_init();
    g_w9_deallocs = 0;
    Class holder = class_create("T9Holder2", Object);
    class_addProperty(holder, "target", OOP_PROP_WEAK);
    Class tracked = w9_tracked("T9Target2");
    id h = send(holder, sel("new"));
    id t = send(tracked, sel("new"));
    send(h, sel("setTarget:"), t);
    send(h, sel("release"));                 /* holder dealloc must unlink from t */
    send(t, sel("release"));                 /* target dealloc must not touch freed link */
    TEST_ASSERT_INT_EQ(g_w9_deallocs, 1);
    /* target's list must still be usable: link a fresh holder and target */
    id h2 = send(holder, sel("new"));
    id t2 = send(tracked, sel("new"));
    send(h2, sel("setTarget:"), t2);
    send(h2, sel("release"));
    send(t2, sel("release"));
    TEST_ASSERT_INT_EQ(g_w9_deallocs, 2);
}
static void test_weak_to_immortal_and_clear(void) {
    oop_runtime_init();
    Class holder = class_create("T9Holder3", Object);
    class_addProperty(holder, "target", OOP_PROP_WEAK);
    id h = send(holder, sel("new"));
    send(h, sel("setTarget:"), String);
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), String);
    send(h, sel("setTarget:"), nil);
    TEST_ASSERT_PTR_EQ(send(h, sel("target")), nil);
    send(h, sel("release"));
}

void oop_register_weak_tests(void) {
    oop_test_add("weak_property_auto_nil_and_reassign", test_weak_property_auto_nil_and_reassign, 0);
    oop_test_add("weak_holder_dealloc_unregisters", test_weak_holder_dealloc_unregisters, 0);
    oop_test_add("weak_to_immortal_and_clear", test_weak_to_immortal_and_clear, 0);
}
```

- [ ] **Step 2: 运行测试确认失败**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 失败（WEAK 属性未实现/目标释放后不置 nil 或不解除链接）。确认测试已注册。

- [ ] **Step 3: 实现弱引用机制**

- `object.c` 按设计 6.6.3 实现 `oop_weak_load` / `oop_weak_store`（槽按 `oop_weak_link **` 解释；同目标直接返回；摘除旧链接并释放节点；新目标非 nil 时头插到 `target->weak_targets`）。内部准备 `unlink_weak_link(link)`（按 `prev/next` 摘链）。
- `oop_release_raw` 在 `refcount` 减到 0、调用 `dealloc` **之前**：遍历 `self->weak_targets`，每个 `link` 置 `link->target = nil; link->prev = link->next = NULL;`，然后 `self->weak_targets = NULL`。
- `oop_property_get_imp`：`WEAK` 返回 `oop_weak_load(slot)`；`oop_property_set_imp`：WEAK 分支用当前目标与 `newv` 比同指针（`oop_weak_load(slot)`），不同则 `oop_weak_store(slot, newv)`。
- Object dealloc 的字段清理：`WEAK` 槽取 `oop_weak_link *link`；若 `link` 非空：若 `link->target != nil` 则从目标链表摘除；`free(link)`；槽置空。

- [ ] **Step 4: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部 PASS。

---

### Task 10: Array

**Files:**
- Modify: `src/oop_internal.h`, `src/runtime.c`, `CMakeLists.txt`, `tests/test_main.c`
- Create: `src/array.c`, `tests/test_array.c`

**Interfaces:**
- Consumes: `oop_alloc_raw`、raw retain/release、`send`、`oop_number_to_index`、`oop_autorelease_return`、String（description 内部构建）。
- Produces（公开，Array 实例方法）：`init`、`count`、`objectAtIndex:`、`addObject:`、`replaceObjectAtIndex:withObject:`、`removeObjectAtIndex:`、`removeAllObjects`、`containsObject:`、`isEqual:`、`hash`、`description`、`copy`、`dealloc`。
- Produces（内部）：`struct oop_array { struct oop_object base; id *items; size_t count; size_t capacity; };`、`void oop_array_install(void)`；`oop_runtime_init` 在 String 安装之后调用。

- [ ] **Step 1: 写失败测试 `tests/test_array.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static int g_a10_deallocs;
static id a10_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; g_a10_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static Class a10_tracked(const char *name) {
    Class c = class_create(name, Object);
    class_addMethod(c, sel("dealloc"), a10_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}
static unsigned long long arr_count(id a) { return unbox_ullong(send(a, sel("count"))); }
static id arr_at(id a, int i) {
    id idx = box_int(i); id v = send(a, sel("objectAtIndex:"), idx); send(idx, sel("release")); return v;
}
static int arr_eq(id a, id b) { return unbox_bool(send(a, sel("isEqual:"), b)); }
static unsigned long long arr_hash(id a) { return unbox_ullong(send(a, sel("hash"))); }

static void test_array_add_replace_remove_retain(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_a10_deallocs = 0;
    Class tracked = a10_tracked("T10Tracked");
    id a = send(Array, sel("new"));
    TEST_ASSERT_INT_EQ(arr_count(a), 0);
    id t = send(tracked, sel("new"));
    send(a, sel("addObject:"), t);
    TEST_ASSERT_INT_EQ(arr_count(a), 1);
    TEST_ASSERT_PTR_EQ(arr_at(a, 0), t);
    send(t, sel("release"));                  /* array still holds t */
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 0);
    id idx = box_int(0);
    id t2 = send(tracked, sel("new"));
    send(a, sel("replaceObjectAtIndex:withObject:"), idx, t2);
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 1);    /* old t released */
    TEST_ASSERT_PTR_EQ(arr_at(a, 0), t2);
    send(a, sel("replaceObjectAtIndex:withObject:"), idx, t2); /* same element again: safe */
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 1);
    send(t2, sel("release"));                 /* caller's +1 gone; array holds t2 */
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 1);
    send(a, sel("removeObjectAtIndex:"), idx);
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 2);
    TEST_ASSERT_INT_EQ(arr_count(a), 0);
    send(idx, sel("release"));
    send(a, sel("release"));
    id b = send(Array, sel("new"));
    send(b, sel("addObject:"), null_object()); /* Null boxes nil for containers */
    TEST_ASSERT_PTR_EQ(arr_at(b, 0), null_object());
    send(b, sel("release"));
    send(pool, sel("drain"));
}
static void test_array_contains_equality_hash_copy(void) {
    oop_runtime_init();
    id pool = make_pool();
    id s1 = string_from_cstr("alpha"); id s2 = string_from_cstr("beta");
    id s3 = string_from_cstr("alpha"); id s4 = string_from_cstr("gamma");
    id a = send(Array, sel("new")); id b = send(Array, sel("new"));
    send(a, sel("addObject:"), s1); send(a, sel("addObject:"), s2);
    send(b, sel("addObject:"), s3); send(b, sel("addObject:"), s2);
    TEST_ASSERT(unbox_bool(send(a, sel("containsObject:"), s3)));
    TEST_ASSERT(!unbox_bool(send(a, sel("containsObject:"), s4)));
    TEST_ASSERT(arr_eq(a, b));
    TEST_ASSERT(arr_hash(a) == arr_hash(b));
    id c = send(a, sel("copy"));              /* +1 */
    send(a, sel("addObject:"), s4);
    TEST_ASSERT_INT_EQ(arr_count(c), 2);
    TEST_ASSERT_INT_EQ(arr_count(a), 3);
    TEST_ASSERT(!arr_eq(a, b));
    TEST_ASSERT(strstr(string_cstr(send(a, sel("description"))), "alpha") != NULL);
    send(c, sel("release")); send(a, sel("release")); send(b, sel("release"));
    send(s1, sel("release")); send(s2, sel("release")); send(s3, sel("release")); send(s4, sel("release"));
    send(pool, sel("drain"));
}
static void test_array_growth_and_remove_all(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_a10_deallocs = 0;
    Class tracked = a10_tracked("T10TrackedGrow");
    id a = send(Array, sel("new"));
    id keep[100];
    for (int i = 0; i < 100; i++) {
        keep[i] = send(tracked, sel("new"));
        send(a, sel("addObject:"), keep[i]);
    }
    TEST_ASSERT_INT_EQ(arr_count(a), 100);
    for (int i = 0; i < 100; i++) TEST_ASSERT_PTR_EQ(arr_at(a, i), keep[i]);
    send(a, sel("removeAllObjects"));
    TEST_ASSERT_INT_EQ(arr_count(a), 0);
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 100);  /* array released its 100 refs; caller still owns keep[] */
    for (int i = 0; i < 100; i++) send(keep[i], sel("release"));
    TEST_ASSERT_INT_EQ(g_a10_deallocs, 200);
    send(a, sel("release"));
    send(pool, sel("drain"));
}
static void test_abort_array_out_of_bounds(void) {
    oop_runtime_init();
    id a = send(Array, sel("new"));
    id idx = box_int(0);
    (void)send(a, sel("objectAtIndex:"), idx);
}
static void test_abort_array_add_nil(void) {
    oop_runtime_init();
    id a = send(Array, sel("new"));
    (void)send(a, sel("addObject:"), nil);
}

void oop_register_array_tests(void) {
    oop_test_add("array_add_replace_remove_retain", test_array_add_replace_remove_retain, 0);
    oop_test_add("array_contains_equality_hash_copy", test_array_contains_equality_hash_copy, 0);
    oop_test_add("array_growth_and_remove_all", test_array_growth_and_remove_all, 0);
    oop_test_add("abort_array_out_of_bounds", test_abort_array_out_of_bounds, 1);
    oop_test_add("abort_array_add_nil", test_abort_array_add_nil, 1);
}
```

- [ ] **Step 2: 运行测试确认失败**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 链接失败（Array 尚未安装/构造）。确认测试已注册。

- [ ] **Step 3: 实现 `src/array.c`**

- `array.c` 内部静态 `reserve(a, need)`：容量不足从 8 开始翻倍到 `>= need`，`realloc`，OOM 终止。
- 按设计 6.9.7 实现全部方法：`init`（空，返回 self）；`count`；`objectAtIndex:`（`oop_number_to_index(args[0])` 后 `>= count` 终止，返回借出元素）；`addObject:`（nil 终止；先 `reserve(count+1)`，再 `oop_retain_raw(arg)` 存入）；`replaceObjectAtIndex:withObject:`（索引越界或新值 nil 终止；`oop_retain_raw(new)` → 写入槽 → `oop_release_raw(old)`，同指针也安全）；`removeObjectAtIndex:`（越界终止；取出旧元素、`memmove` 前移、`count--`、`oop_release_raw(old)`）；`removeAllObjects`（逐个 release、`count = 0`）；`containsObject:`（nil 终止；循环 `send(items[i], sel("isEqual:"), arg)` 并 `unbox_bool`）；`isEqual:`（非 Array/nil 为假；count 相同且逐元素 isEqual）；`hash`（`h = count; h = h * 31 + elemHash` 逐元素）；`description`（用 `send(send(String, alloc), init)` 创建可变 String，逐个 `appendString:` 拼接 `"["`、元素 description、`", "`、`"]"`，最后 `oop_autorelease_return`；创建的临时 String 从 `string_from_cstr` 得到的 +1 需要 `release` 或用后即释，最终由池回收）；`copy`（新 Array，逐个 `addObject:` 原元素并返回 +1，不 autorelease）；`dealloc`（release 全部元素、`free(items)`、`return sendSuper(self, _cmd, sel("dealloc"));`）。
- `oop_array_install()`：设 `instance_size = sizeof(struct oop_array)`，安装方法，`oop_finalize_builtin(Array)`；在 `oop_runtime_init` 中 String 之后调用。

- [ ] **Step 4: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部 PASS。

---

### Task 11: Dictionary

**Files:**
- Modify: `src/oop_internal.h`, `src/runtime.c`, `CMakeLists.txt`, `tests/test_main.c`
- Create: `src/dictionary.c`, `tests/test_dictionary.c`

**Interfaces:**
- Consumes: `oop_alloc_raw`、raw retain/release、`send`、`oop_autorelease_return`、String/Array/Number/Null。
- Produces（公开，Dictionary 实例方法）：`init`、`count`、`objectForKey:`、`setObject:forKey:`、`removeObjectForKey:`、`removeAllObjects`、`allKeys`、`isEqual:`、`hash`、`description`、`copy`、`dealloc`。
- Produces（内部）：`struct oop_dictionary { struct oop_object base; struct oop_dict_entry *entries; size_t capacity; size_t count; size_t tombs; };`（条目含 `hash/key/value/state`，state 取 EMPTY/FULL/TOMBSTONE；具体字段名实现自定）、`void oop_dictionary_install(void)`；`oop_runtime_init` 在 Array 之后调用。

- [ ] **Step 1: 写失败测试 `tests/test_dictionary.c`**

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <stdio.h>
#include <string.h>

static id make_pool(void) { return send(send(AutoreleasePool, sel("alloc")), sel("init")); }
static int g_d11_deallocs;
static id d11_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; g_d11_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}
static Class d11_tracked(const char *name) {
    Class c = class_create(name, Object);
    class_addMethod(c, sel("dealloc"), d11_dealloc, OOP_OWNERSHIP_AUTO);
    return c;
}
static void dset(id d, id v, id k) { (void)send(d, sel("setObject:forKey:"), v, k); }
static id dget(id d, id k) { return send(d, sel("objectForKey:"), k); }
static unsigned long long dcount(id d) { return unbox_ullong(send(d, sel("count"))); }
static id skey(const char *s) { return string_from_cstr(s); }

static void test_dictionary_basic_and_key_copy_isolation(void) {
    oop_runtime_init();
    id pool = make_pool();
    id d = send(Dictionary, sel("new"));
    id k = skey("key"); id v = box_int(7);
    dset(d, v, k);
    send(k, sel("release")); send(v, sel("release"));
    TEST_ASSERT_INT_EQ(dcount(d), 1);
    id kk = skey("key");
    TEST_ASSERT_PTR_EQ(dget(d, kk), v);       /* equal key object finds stored value */
    send(kk, sel("release"));
    id keys = send(d, sel("allKeys"));        /* +0 autoreleased Array */
    TEST_ASSERT_INT_EQ(unbox_ullong(send(keys, sel("count"))), 1);
    id idx = box_int(0);
    id storedKey = send(keys, sel("objectAtIndex:"), idx);
    send(idx, sel("release"));
    TEST_ASSERT(strcmp(string_cstr(storedKey), "key") == 0);
    send(d, sel("release"));
    send(pool, sel("drain"));
}
static void test_dictionary_key_copy_isolates_mutation(void) {
    oop_runtime_init();
    id pool = make_pool();
    id d = send(Dictionary, sel("new"));
    id k = skey("key"); id v = box_int(8);
    dset(d, v, k); send(v, sel("release"));
    id bang = skey("!");
    send(k, sel("appendString:"), bang); send(bang, sel("release")); /* caller's key becomes "key!" */
    id k1 = skey("key"); id k2 = skey("key!");
    TEST_ASSERT_PTR_EQ(dget(d, k1), v);
    TEST_ASSERT_PTR_EQ(dget(d, k2), nil);
    send(k1, sel("release")); send(k2, sel("release"));
    send(d, sel("removeObjectForKey:"), k);   /* "key!" is not a stored key -> no-op */
    TEST_ASSERT_INT_EQ(dcount(d), 1);
    send(k, sel("release")); send(d, sel("release"));
    send(pool, sel("drain"));
}
static void test_dictionary_same_value_set_twice_and_remove(void) {
    oop_runtime_init();
    id pool = make_pool();
    g_d11_deallocs = 0;
    Class tracked = d11_tracked("T11Tracked");
    id d = send(Dictionary, sel("new"));
    id k = skey("k"); id v = send(tracked, sel("new"));
    dset(d, v, k); dset(d, v, k);             /* same value object, same key */
    TEST_ASSERT_INT_EQ(g_d11_deallocs, 0);
    TEST_ASSERT_PTR_EQ(dget(d, k), v);
    send(v, sel("release"));                  /* dict holds its own retain */
    TEST_ASSERT_INT_EQ(g_d11_deallocs, 0);
    send(k, sel("release"));                  /* dict holds a private copy of key */
    id q = skey("k");
    send(d, sel("removeObjectForKey:"), q);
    send(q, sel("release"));
    TEST_ASSERT_INT_EQ(g_d11_deallocs, 1);
    TEST_ASSERT_INT_EQ(dcount(d), 0);
    send(d, sel("release"));
    send(pool, sel("drain"));
}
static void test_dictionary_equality_hash_copy_null_and_number_keys(void) {
    oop_runtime_init();
    id pool = make_pool();
    id d1 = send(Dictionary, sel("new")); id d2 = send(Dictionary, sel("new"));
    id va = box_int(1); id vb = box_int(2);
    id k1 = skey("a"); id k2 = skey("b");
    dset(d1, va, k1); dset(d1, vb, k2);
    dset(d2, vb, k2); dset(d2, va, k1);       /* different insertion order */
    TEST_ASSERT(unbox_bool(send(d1, sel("isEqual:"), d2)));
    TEST_ASSERT(unbox_ullong(send(d1, sel("hash"))) == unbox_ullong(send(d2, sel("hash"))));
    id c = send(d1, sel("copy"));
    id vc = box_int(3); id k3 = skey("c");
    dset(d1, vc, k3);
    TEST_ASSERT_INT_EQ(dcount(c), 2);
    TEST_ASSERT_INT_EQ(dcount(d1), 3);
    TEST_ASSERT(!unbox_bool(send(d1, sel("isEqual:"), d2)));
    dset(c, null_object(), k3);               /* Null stores nil value inside container */
    TEST_ASSERT_PTR_EQ(dget(c, k3), null_object());
    id nk1 = box_int(99); id nk2 = box_int(99);
    dset(d1, va, nk1);
    TEST_ASSERT_PTR_EQ(dget(d1, nk2), va);
    send(nk1, sel("release")); send(nk2, sel("release"));
    send(d1, sel("removeObjectForKey:"), k3);
    send(c, sel("release")); send(d1, sel("release")); send(d2, sel("release"));
    send(va, sel("release")); send(vb, sel("release")); send(vc, sel("release"));
    send(k1, sel("release")); send(k2, sel("release")); send(k3, sel("release"));
    send(pool, sel("drain"));
}
static void test_dictionary_growth_delete_reinsert(void) {
    /* 插入 k0..k99；逐个查询；删除 k0..k49；重新插入 k0..k49 为 1000+i；再查询全部 100 个；
       全程用独立生成的 String 键与 box_int 值，用完释放自己那份 +1。 */
    oop_runtime_init();
    id pool = make_pool();
    id d = send(Dictionary, sel("new"));
    char buf[32];
    for (int i = 0; i < 100; i++) {
        snprintf(buf, sizeof buf, "k%d", i);
        id k = skey(buf); id v = box_int(i); dset(d, v, k); send(k, sel("release")); send(v, sel("release"));
    }
    TEST_ASSERT_INT_EQ(dcount(d), 100);
    for (int i = 0; i < 100; i++) {
        snprintf(buf, sizeof buf, "k%d", i);
        id k = skey(buf); id got = dget(d, k); send(k, sel("release"));
        TEST_ASSERT(got != nil); TEST_ASSERT_INT_EQ(unbox_int(got), i);
    }
    for (int i = 0; i < 50; i++) {
        snprintf(buf, sizeof buf, "k%d", i);
        id k = skey(buf); send(d, sel("removeObjectForKey:"), k); send(k, sel("release"));
    }
    TEST_ASSERT_INT_EQ(dcount(d), 50);
    for (int i = 0; i < 50; i++) {
        snprintf(buf, sizeof buf, "k%d", i);
        id k = skey(buf); id v = box_int(1000 + i); dset(d, v, k); send(k, sel("release")); send(v, sel("release"));
    }
    TEST_ASSERT_INT_EQ(dcount(d), 100);
    for (int i = 0; i < 100; i++) {
        snprintf(buf, sizeof buf, "k%d", i);
        id k = skey(buf); id got = dget(d, k); send(k, sel("release"));
        TEST_ASSERT(got != nil); TEST_ASSERT_INT_EQ(unbox_int(got), i < 50 ? 1000 + i : i);
    }
    send(d, sel("release"));
    send(pool, sel("drain"));
}
static void test_abort_dictionary_nil_value(void) {
    oop_runtime_init();
    id d = send(Dictionary, sel("new")); id k = skey("k");
    (void)send(d, sel("setObject:forKey:"), nil, k);
}
static void test_abort_dictionary_nil_key(void) {
    oop_runtime_init();
    id d = send(Dictionary, sel("new")); id v = box_int(1);
    (void)send(d, sel("setObject:forKey:"), v, nil);
}

void oop_register_dictionary_tests(void) {
    oop_test_add("dictionary_basic_and_key_copy_isolation", test_dictionary_basic_and_key_copy_isolation, 0);
    oop_test_add("dictionary_key_copy_isolates_mutation", test_dictionary_key_copy_isolates_mutation, 0);
    oop_test_add("dictionary_same_value_set_twice_and_remove", test_dictionary_same_value_set_twice_and_remove, 0);
    oop_test_add("dictionary_equality_hash_copy_null_and_number_keys", test_dictionary_equality_hash_copy_null_and_number_keys, 0);
    oop_test_add("dictionary_growth_delete_reinsert", test_dictionary_growth_delete_reinsert, 0);
    oop_test_add("abort_dictionary_nil_value", test_abort_dictionary_nil_value, 1);
    oop_test_add("abort_dictionary_nil_key", test_abort_dictionary_nil_key, 1);
}
```

- [ ] **Step 2: 运行测试确认失败**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 链接失败（Dictionary 尚未安装）。确认测试已注册。

- [ ] **Step 3: 实现 `src/dictionary.c`**

- 数据结构与探测：开放寻址（线性探测）即可，条目状态 `EMPTY`/`FULL`/`TOMBSTONE`；容量为 2 的幂（起始 8）；当 `(count + tombs + 1) * 4 >= capacity * 3` 时：若 `count` 较小可原地 `capacity` 重建，否则翻倍后重建；重建只保留 FULL 条目。`hash & (capacity - 1)` 取起始桶。
- 键哈希：`uint64_t oop_dict_key_hash(id key)`：`send(key, sel("hash"))` → `unbox_ullong`。键相等：先比哈希，再 `send(existingKey, sel("isEqual:"), key)` → `unbox_bool`。
- 按设计 6.9.8 实现全部方法，注意：
  - `setObject:forKey:`：两个参数都非 nil，否则终止；先算哈希；必要时先扩容重建；探测：遇到同哈希且键相等的 FULL 条目 → **先 `oop_retain_raw(newValue)`，再 `oop_release_raw(oldValue)`，写新值，保留原键**，返回 nil（不创建新键副本）；遇到 EMPTY/探测结束未找到 → `id newKey = send(key, sel("copy"))`（+1，若 copy 返回 nil 视为契约破坏可终止），`oop_retain_raw(value)`，写入新条目（复用第一个 TOMBSTONE 槽或 EMPTY 槽，维护 count/tombs），返回 nil。
  - `objectForKey:`：键为 nil 返回 nil；探测 FULL 比较，遇 EMPTY 停止，跳过 TOMBSTONE；找到返回值（借出），否则 nil。
  - `removeObjectForKey:`：键为 nil 返回 nil；找到后 `oop_release_raw(key); oop_release_raw(value);` 清空 key/value、状态置 TOMBSTONE、`count--; tombs++`；返回 nil。
  - `removeAllObjects`：release 所有 FULL 条目的键和值，全部状态置 EMPTY，`count = tombs = 0`。
  - `allKeys`：新建 Array（`send(send(Array, alloc), init)` 或直接内部构造），对所有 FULL 条目 `addObject:` 键；`oop_autorelease_return` 后返回（+0）。
  - `isEqual:`：参数必须是 Dictionary 否则假（nil 为假）；count 相同；对 self 每个 FULL 条目 `send(other, sel("objectForKey:"), selfKey)` 非 nil 且 `send(selfVal, sel("isEqual:"), otherVal)` 为真；全部满足为真。返回值一律 autoreleased `box_bool`。
  - `hash`：顺序无关：`h = 0;` 对每个 FULL 条目 `h ^= oop_hash_u64(keyHash + 0x9e3779b97f4a7c15ULL * (valueHash + 1));`（任意对称组合，只需相等字典哈希相同）；返回 autoreleased `box_ullong`。
  - `description`：类似 Array，用可变 String 拼 `"{ "`、`键 description`、`" = "`、`值 description`、`"; "` 循环、`"}"`，返回 autoreleased String。
  - `copy`：`id c = send(send(Dictionary, alloc), init);` 遍历自身 FULL 条目，`send(c, sel("setObject:forKey:"), value, key)`（键会再被 copy、值被 retain）；返回 c（+1，不 autorelease）。
  - `dealloc`：release 所有 FULL 条目键值，`free(entries)`，`return sendSuper(self, _cmd, sel("dealloc"));`。
- `oop_dictionary_install()`：设 `instance_size = sizeof(struct oop_dictionary)`，安装全部方法，`oop_finalize_builtin(Dictionary)`；在 `oop_runtime_init` 中 Array 之后调用。

- [ ] **Step 4: 运行测试确认通过**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部 PASS。

---

### Task 12: 完整示例 `person_demo` 与集成验证

**Files:**
- Modify: `CMakeLists.txt`（加入 `examples/person_demo.c`、`tests/test_integration.c`，加 `oop_demo` 可执行目标并链接 `oop`，同样加严格警告选项；将 `oop_demo` 注册为 CTest 用例 `add_test(NAME oop_demo COMMAND oop_demo)`），`tests/test_main.c`（调用 `oop_register_integration_tests()`）
- Create: `examples/person_demo.c`, `tests/test_integration.c`

**Interfaces:**
- Consumes: 前 11 个任务的全部公开 API。
- Produces: 可执行文件 `oop_demo`；测试模块 `void oop_register_integration_tests(void)`。

- [ ] **Step 1: 写失败集成测试 `tests/test_integration.c`**

至少包含一个完整场景（Runtime-assembled Animal/Person）：

```c
#include "oop/oop.h"
#include "test_harness.h"
#include <string.h>

static Class g_i_animal, g_i_person;
/* 公开 API 里没有内部辅助 oop_autorelease_return：返回 +0 新对象前先 send(obj, sel("autorelease")) */
static id ar_ret(id obj) { return send(obj, sel("autorelease")); }
static id animal_speak(id self, Method _cmd, const id *args, size_t argc) {
    (void)self; (void)_cmd; (void)args; (void)argc;
    return ar_ret(string_from_cstr("..."));
}
static id person_speak(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc;
    id base = sendSuper(self, _cmd, sel("speak"));   /* +0 "..." */
    id out = send(base, sel("copy"));                /* +1 copy */
    id tail = string_from_cstr(" I am a person.");
    send(out, sel("appendString:"), tail);
    send(tail, sel("release"));
    return ar_ret(out);
}
static id person_greet(id self, Method _cmd, const id *args, size_t argc) {
    (void)_cmd; (void)args; (void)argc;
    id name = send(self, sel("name"));
    id out = string_from_cstr("Hello, ");
    id bang = string_from_cstr("!");
    send(out, sel("appendString:"), name);
    send(out, sel("appendString:"), bang);
    send(bang, sel("release"));
    return ar_ret(out);
}
static id animal_species(id self, Method _cmd, const id *args, size_t argc) {
    (void)self; (void)_cmd; (void)args; (void)argc;
    return ar_ret(string_from_cstr("Animal"));
}
static int g_i_person_deallocs;
static id person_dealloc(id self, Method _cmd, const id *args, size_t argc) {
    (void)args; (void)argc; g_i_person_deallocs++;
    return sendSuper(self, _cmd, sel("dealloc"));
}

static void test_runtime_assembled_person_with_super_and_weak(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));
    g_i_animal = class_create("T12Animal", Object);
    class_addProperty(g_i_animal, "name", OOP_PROP_STRONG);
    class_addMethod(g_i_animal, sel("speak"), animal_speak, OOP_OWNERSHIP_AUTO);
    class_addClassMethod(g_i_animal, sel("species"), animal_species, OOP_OWNERSHIP_AUTO);
    g_i_person = class_create("T12Person", g_i_animal);
    class_addProperty(g_i_person, "friend", OOP_PROP_WEAK);
    class_addProperty(g_i_person, "age", OOP_PROP_COPY);
    class_addMethod(g_i_person, sel("speak"), person_speak, OOP_OWNERSHIP_AUTO);
    class_addMethod(g_i_person, sel("greet"), person_greet, OOP_OWNERSHIP_AUTO);
    class_addMethod(g_i_person, sel("dealloc"), person_dealloc, OOP_OWNERSHIP_AUTO);
    class_finalize(g_i_person);
    g_i_person_deallocs = 0;

    id p = send(g_i_person, sel("new"));
    id n = string_from_cstr("Alice"); send(p, sel("setName:"), n); send(n, sel("release"));
    id age = box_int(30); send(p, sel("setAge:"), age); send(age, sel("release"));
    id friend = send(g_i_person, sel("new"));
    send(p, sel("setFriend:"), friend);
    TEST_ASSERT_PTR_EQ(send(p, sel("friend")), friend);
    send(friend, sel("release"));
    TEST_ASSERT_PTR_EQ(send(p, sel("friend")), nil);   /* weak auto-nils */
    TEST_ASSERT_INT_EQ(g_i_person_deallocs, 1);        /* the friend (also a Person) was deallocated */
    g_i_person_deallocs = 0;                           /* reset before checking p's own dealloc */
    TEST_ASSERT(strcmp(string_cstr(send(p, sel("greet"))), "Hello, Alice!") == 0);
    TEST_ASSERT(strcmp(string_cstr(send(p, sel("speak"))), "... I am a person.") == 0);
    TEST_ASSERT(strcmp(string_cstr(send(g_i_animal, sel("species"))), "Animal") == 0);
    TEST_ASSERT(unbox_bool(send(p, sel("isKindOf:"), g_i_animal)));
    id keys = send(p, sel("class"));                    /* class object identity */
    TEST_ASSERT_PTR_EQ(keys, g_i_person);
    send(p, sel("release"));
    TEST_ASSERT_INT_EQ(g_i_person_deallocs, 1);
    send(pool, sel("drain"));
}

void oop_register_integration_tests(void) {
    oop_test_add("runtime_assembled_person_with_super_and_weak", test_runtime_assembled_person_with_super_and_weak, 0);
}
```

- [ ] **Step 2: 运行测试确认失败**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: `oop_demo` 目标尚未创建/链接失败；确认测试与示例目标已加入 CMake，测试已注册；实现示例后转绿。

- [ ] **Step 3: 实现 `examples/person_demo.c`**

程序结构：`int main(void)` → `oop_runtime_init()` → 建外层池 → 按设计文档第 7 节演示清单实现并打印：
- 运行时组装 `Animal`（属性 `name` strong、实例方法 `speak`、类方法 `species`）与子类 `Person`（属性 `friend` weak、`age` copy；覆盖 `speak` 并用 `sendSuper` 调父类；新增 `greet`；覆盖 `dealloc` 打印后调 `sendSuper`）；`class_finalize(Person)`。
- 创建 Person，设置 name/age，创建 friend 并设 weak，释放 friend 后打印 weak 字段已为 nil（`printf("weak friend after release: %s\n", send(p, sel("friend")) == nil ? "nil" : "non-nil")`）。
- 调用 `greet`、`speak`、类方法 `species`，打印 descriptions；打印 `Person`/meta 的 `class`、`superclass` 结果。
- 装箱拆箱：`box_int` 创建数、`unbox_double` 等；`Number` 的 `isEqual:`（在池内）。
- 容器：Array 装 String/Number/Null；Dictionary 以 String 为键、Null 作为空值；打印 count/description/allKeys。
- 嵌套 autorelease pool：内层池 drain 演示对象释放，dealloc 打印顺序；无异常。
- 收尾：释放自己拥有的对象、drain 外层池，打印 `"demo finished"`，`return 0`。
- 代码只使用公开头 `<oop/oop.h>`，不得包含 `src/oop_internal.h`；所有返回 +1 的临时对象按所有权规则 release 或 autorelease；`-Wextra` 下未使用参数显式 `(void)`。

- [ ] **Step 4: 构建并运行全部测试与示例**

Run: `cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug; cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部用例（包括 `oop_demo`）PASS，零警告。

Run: `./build/oop_demo.exe`（若输出目录不同，用 `cmake --build build` 后实际生成的 `oop_demo` 路径）
Expected: 退出码 0；输出包含 `"Hello, Alice!"`、`"... I am a person."`、`"Animal"`、`"weak friend after release: nil"`、容器内容与 `"demo finished"`；dealloc 打印发生在对应 release/drain 之后。

- [ ] **Step 5: 最终全量验证**

Run: `cmake --build build; ctest --test-dir build --output-on-failure`
Expected: 全部测试通过；对照设计文档第 8 节“完成定义”逐条自查测试覆盖。
