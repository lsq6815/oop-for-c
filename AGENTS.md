# AGENTS.md

本文件给在此仓库工作的编码 agent 使用。改动前先读本文件、设计文档和实现计划；设计文档是语义的最终依据。

## 权威文档

- 设计文档：`docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md`
- 实现计划：`docs/superpowers/plans/2026-12-31-oop-c-runtime.md`
- 公开 API：`include/oop/oop.h`（唯一公开头）
- 示例：`examples/person_demo.c`
- 用户文档：`README.md`（英文）、`README_zh.md`（中文）

## 硬约束（不得违反）

- **纯 C11 + 标准库**：`-std=c11 -Wall -Wextra -Wpedantic -Werror`，CMake 关闭扩展（`CMAKE_C_EXTENSIONS OFF`）。不用 GNU 扩展、不用平台 API、不引入第三方依赖。`##__VA_ARGS__` 第一版不使用。
- **单线程**：引用计数是普通整数，不加锁、不用原子操作。除非设计文档先改，否则不要引入线程相关东西。
- **用户类只走 runtime**：用户类用 `class_create` / `class_addProperty` / `class_addMethod` / `class_addClassMethod` / `class_replaceMethod` / `class_finalize` 组装，不允许用户手写结构体布局或 vtable。内置类可以手工打底（自己设 `instance_size`、直接安装方法），这是唯一例外。
- **统一方法签名**：所有 IMP 必须是 `typedef id (*IMP)(id self, Method _cmd, const id *args, size_t argc)`；无返回值语义的方法返回 `nil`；`argc` 恒等于 `_cmd` 选择器的冒号数；`_cmd` 是实际查找到的 Method 对象。未使用参数以 `(void)param;` 消警告。
- **`send` 只接受和返回对象**：参数与返回值只能是对象指针（`id`/`Class`/`SEL`/`Method`/`Property` 或 `nil`）。原生值只能通过 C 函数原语手动装箱/拆箱（`box_*` / `unbox_*`、`box_ptr` / `unbox_ptr`、`string_from_*`、`string_cstr`）。
- **字段不直接暴露**：`Property` 就是字段的运行时对象；getter/setter 是自动生成的普通 Method，走 `send`。不要新增独立的 ivar 描述对象，也不支持无存储槽的 Property。
- **失败即终止**：违反契约通过 `oop_fatal("...")` 打印 `oop: ...` 到 `stderr` 并 `abort()`，不返回错误码、不做异常。`send(nil, ...)` 返回 `nil`；找不到选择器终止。
- **字段只能在定型前加**；方法定型前后都能新增/替换，且无缓存、立即生效。不要在未同步修改设计文档的情况下新增方法缓存。
- **MRC 所有权**：`alloc`/`new`/`copy`/`mutableCopy`（选择器第一个词精确匹配）默认 +1，其余 +0；`Method` 上记录最终 `returns_owned` 标志。+1 对象作为参数传给 setter/容器时，调用者的 +1 不转移：被调方自己 retain/copy，调用者仍须释放自己的 +1。需要活跃 `AutoreleasePool` 的方法（返回新 +0 对象）必须先在池内调用；池只能 `alloc`+`init`/`new` 创建、`drain` 结束。
- **不要破坏文档化的边界行为**：抽象类 `Value` 具体要求 `isEqual:`、`hash`、`copy`、`description`；`Null`/`Selector`/`Method`/`Property` 类是 `INTERNAL`，不能直接 `alloc`；`Null` 单例、类、元类、Selector、Method、Property 永生（retain/release 空操作，`retainCount == ULLONG_MAX`，`dealloc` 终止）。

## 内置实现中的关键不变量（改相关代码时要保持）

- **实例大小**：所有内置类与元类必须有合法的 `instance_size`（元类为 `sizeof(struct oop_class)`，`Value` 为 `sizeof(struct oop_object)` 等）。`class_finalize`、`oop_finalize_builtin`、`oop_alloc_raw` 有最小尺寸守卫，不要移除。
- **对象头 / 布局**：`struct oop_object`（`isa`、`refcount`、`flags`、`weak_targets`）是所有对象的前缀；字段槽为指针大小，偏移在定型时从父类 `instance_size` 起算并写回 `Property.offset`。内置类可以用带额外 C 字段的结构体并手工设定 `instance_size`。
- **销毁流程**：引用计数到 0 → 先把所有指向自己的 weak 链接的 `target` 置 `nil` 并从目标链表摘除 → `dealloc`（沿类链清理字段：strong/copy release、weak 摘链释放、assign 置空）→ `free`。`dealloc` 期间禁止 retain 自己（refcount 0 会终止）。
- **重入安全（重要）**：
  - `Array` 的 `containsObject:`、`isEqual:`、`hash`、`description`：先对元素做带 `oop_retain_raw` 的快照，所有用户回调只操作本地快照，返回前逐个 release；绝不跨回调读取 `self->items`/`self->count`。
  - `Dictionary` 的 `isEqual:`、`hash`、`description`、`copy`：先对条目做带 retain 的快照，再回调。
  - `Dictionary` 的 `objectForKey:`、`setObject:forKey:`、`removeObjectForKey:`：临时 retain `self` 与键/已存键；每次用户回调（`hash`/`isEqual:`/`copy`）前记录 `version`，回调后若 `version` 变化立即 `oop_fatal("dictionary mutated during key callback")`；不得在回调后继续使用回调前的表指针/下标。替换值时先 retain 新值、更新条目并 bump version，再 release 旧值；删除时先更新条目/计数并 bump version，再 release 旧键值。
  - `Array`/`Dictionary` 的 `removeAllObjects` 与 `dealloc`：先把底层数组/条目表从对象上摘下并清零 `count`/`items`，再释放元素；`removeAllObjects` 还要临时 raw retain `self`，防止元素 `dealloc` 重入释放容器。
  - 涉及释放旧对象的 mutator 必须先完成自身状态更新，再 `oop_release_raw(old)`；释放之后不要再访问该条目/槽/容器内部。
  - 修改这些代码时，为任何新的回调路径补“回调中修改容器”的回归测试。
- **Object description**：动态分配足够空间（类名可任意长），格式 `<类名: 0x地址>`，返回 autoreleased String。

## 构建与测试

在仓库根目录：

```sh
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/oop_demo.exe        # POSIX: ./build/oop_demo
```

- `CMakeLists.txt` 用 `file(GLOB CONFIGURE_DEPENDS src/*.c tests/*.c)`，新增 `src/*.c` 或 `tests/*.c` 后重新配置即可自动纳入；`examples/person_demo.c` 存在时会生成 `oop_demo` 并注册 CTest。
- 改动库代码必须补/改测试，并跑完整 `ctest`（多个中止子进程测试较慢，通常 15–20 秒）；改动影响可见行为时手动跑一次 `oop_demo`。不要只在单个用例通过后就宣称完成。

## 测试约定

- 测试驱动在 `tests/test_harness.h` / `tests/test_harness.c`；每个测试模块提供 `void oop_register_<area>_tests(void)`，并在 `tests/test_main.c` 中调用。现有模块都已接线；新增模块需在 `test_main.c` 加声明和调用。
- 断言用 `TEST_ASSERT(cond)`、`TEST_ASSERT_PTR_EQ(a, b)`、`TEST_ASSERT_INT_EQ(a, b)`（宏失败只记数不中止，除非显式要求）。
- `oop_test_add(name, fn, expects_abort)`：`expects_abort == 1` 的用例不会被默认循环直接执行，而是由 `oop_test_expect_abort(child_name)` 以 `"<argv0> <child_name>"` 启动子进程，把子进程 stderr 重定向到 `.oop_abort_child.log`，要求子进程非正常返回（拒绝 0/-1/1/2）且日志含 `oop:` 诊断，之后删除日志。写新的预期中止用例时直接 `oop_test_add(..., 1)`，并保证测试函数确实走到 `oop_fatal`；不要在用例里提前 `TEST_ASSERT` 失败。
- 每个非中止用例应自己 `oop_runtime_init()`；类名全局唯一且永生，用例内用唯一前缀（现有：T1…T12、TQA、T8… 等）；新测试用新的唯一前缀/类名。
- 凡是调用会返回 autoreleased 对象的方法（`isEqual:`、`hash`、`count`、`length`、`description`、`allKeys`、`isKindOf:`、`retainCount` 等）的用例，都要先创建并在结尾 `drain` 自己的顶层 `AutoreleasePool`；不要测试“没有池时”的行为，除非该用例专门验证会中止（`expects_abort = 1`）。
- 自己拥有的 +1 对象（`new`/`alloc`、`box_*`、`string_from_*`、`copy`）要显式 `release` 或 `autorelease`；不要依赖进程退出回收资源（中止子进程用例除外）。
- 测试只使用公开头 `<oop/oop.h>`，不要调用内部 `oop_*` 辅助函数；不要 include `src/oop_internal.h`。`examples/person_demo.c` 同理。
- 测试中所有触发回调重入/中止的路径都应保持确定性；固定日志文件 `.oop_abort_child.log` 只适合单进程串行跑测试，不要在同一个 cwd 并行跑两个 `oop_tests`。

## 代码风格与修改建议

- 文件按职责拆分（`src/<class>.c` 负责对应类及其 `oop_<class>_install()`），公开声明集中在 `include/oop/oop.h`，私有结构/辅助函数在 `src/oop_internal.h` 或各自 `.c` 内 `static`。
- 内置类的安装函数由 `src/runtime.c::oop_runtime_init` 按顺序调用（object、autorelease_pool、number、pointer、null、string、array、dictionary）；新增内置模块要同时加声明和调用。
- 字符串是可变字节串（长度 + 末尾 `'\0'`，允许内部 NUL，UTF-8 透传）；容器只有可变版；`Dictionary` 的键插入时 `copy`、值 retain，键/值不得为 `nil`（空值用 `Null` 单例装箱）。
- Number 是单类 + 三档标签存储（signed 64 / unsigned 64 / double）；相等与哈希按数学值且跨类型一致；装箱拆箱/转换规则见设计文档 6.8。
- 新增或修改诊断信息统一以 `oop: ` 开头（`oop_fatal` 已处理前缀），并包含足够定位信息（类名、选择器名等）。
- 提交信息沿用现有前缀：`feat: ...`、`fix: ...`、`test: ...`、`docs: ...`。不要把 `build/`、日志或临时文件提交进仓库。

## 完成前自检

1. 设计文档相应小节是否仍然成立？如行为有意改变，先改设计文档并说明。
2. 是否有新测试覆盖行为与失败路径？中止路径是否真的通过 `oop_fatal` 走到 `abort`？
3. `cmake --build build` 零警告，`ctest --test-dir build --output-on-failure` 全部通过（含 `oop_demo`）。
4. 没有引入编译器扩展、平台 API、第三方依赖，也没有放开用户手写 struct/vtable。
5. 内存/引用计数/weak/autorelease 平衡；回调和重入路径符合上面的不变量。
