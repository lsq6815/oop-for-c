# OOP-for-C 语法糖（Sugar）设计文档

日期：2027-01-01
基线：`V1.0` tag（`e7615c8`）

## 1. 意图

使用者在日常写业务代码时发现直接调用 `send(obj, sel("..."), ...)` 过于繁琐，且谓词、计数、长度、哈希等高频操作返回装箱 `Number*`（`id`）带来大量 `unbox_*` 噪音。使用者反馈的痛点优先级为：

1. `(a)` 每次写 `sel("...")` 字符串和多层括号太累；
2. `(c)` 返回值全是 `id`，`if` 判断与数值比较都要手写 `unbox_*`；
3. `(d)` `retain`/`release`/`autorelease` 调用太频繁，视觉上全是内存管理噪音。

本设计在**完全不修改核心 runtime** 的前提下，引入一套独立的、可选包含的公开语法糖层。

## 2. 目标、非目标、反目标

### 目标

- **小写通用糖**：对象协议（`Object` 层的常见操作）用小写宏实现为轻量语言原语式语法糖（如 `retain`、`release`、`hash`、`equal`）。
- **大写内建类型糖**：内建类特有的选择子用带类前缀的全大写包装（如 `ARRAY_OBJECT_AT_INDEX`），严格按**真实选择子单词**机械映射（下划线分词，冒号直接转为下划线分词边界），不自造缩略动词（不用 `AT` 替代 `OBJECT_AT_INDEX`）。
- **原生返回值**：谓词返回 C `bool`，计数/长度返回 C `size_t`，哈希/引用计数返回 `unsigned long long`，字节值返回 `int`，对象返回 `id`。
- **原生索引参数**：所有下标参数（原本在选择子里是 `Number*`）允许直接传 C `size_t` 原生整数，由糖内部自动装箱并在调用结束后**立即释放临时对象**（不泄漏 +1，也不制造 pool 垃圾）。其余对象参数一律是 `id`。
- **完全隔离**：糖有独立公开头文件目录（`include/oop_sugar/`）和独立测试目录（`tests/sugar/`）。核心头 `<oop/oop.h>` 绝不包含糖；核心测试 `oop_tests` 不包含糖头、不链任何糖库。

### 非目标

- 不修改 `src/core/`、`src/stdlib/`、`src/oop_internal.h` 或 `liboop` 的任何编译产物。
- 不改变 `send` / `sendSuper` / `IMP` 签名、动态派发无缓存、MRC `+1`/`+0` 归属规则或 fail-fast（`oop_fatal`）语义。
- 不为已有的 C 原语函数做重复包装：`box_*`/`unbox_*`/`box`/`unbox_as`、`string_from_cstr`/`string_from_bytes`/`string_cstr`、`null_object`、`object_getClass`/`class_getSuperclass` 等本身就是现成入口，直接继续使用。
- 不包含 `dealloc` 的任何语法糖（`dealloc` 不允许在活着的对象上手动调用，与 Objective-C 一致；pool 的 `dealloc` 同理排除）。

### 反目标（明确禁止的实现方式）

- 禁止宏内部隐式把对象参数转成 C 字符串或把任意 C 数字参数装箱成对象（唯一的例外是明确定义的 `size_t` 下标参数）。
- 禁止 `+1` 临时对象未释放的泄漏写法，例如直接把 `box_ullong(i)` 塞进 `send` 后不 `release`。
- 不使用任何可变参数宏（连标准 `__VA_ARGS__` 也不用），不使用 `##__VA_ARGS__`、`__VA_OPT__`、GNU statement expression `({ ... })` 等任何非标准 C11 扩展（契约检查器继续全局拦截）。
- 禁止宏对参数表达式重复求值（例如不允许宏里写 `((o) != nil ? unbox_bool(send((o), ...)) : false)` 这种把 `o` 展开两次的形式）。

## 3. 约束与运行前提

- 纯 C11（`CMAKE_C_EXTENSIONS OFF`，`-Wall -Wextra -Wpedantic -Werror`），头文件仅包含 `<oop/oop.h>` 与 ISO C11 标准头（`<stdbool.h>`、`<stddef.h>`）。
- **脚手架前提**：糖默认在 runtime 已启动、且当前有活跃 `AutoreleasePool` 的环境下使用。虽然部分糖对外返回原生 C 值，但底层仍调用 `send`；`isEqual:`、`hash`、`count`、`length`、`retainCount`、`byteAt:`、`containsObject:`、`isKindOf:`、`isMemberOf:`、`respondsToSelector:` 的 IMP 内部会创建装箱 `Number` 并通过 `oop_autorelease_return` 放入当前 pool（无 pool 会 abort，且临时对象在 pool `drain` 前一直驻留）。设计文档与头注释必须明确写出这一点；纯索引装箱临时对象由糖立即 `release`，不进入 pool。
- `NULL()` 不可作为宏名：`<stddef.h>` 已定义标准宏 `NULL`，重定义会在 `-Werror` 下失败并破坏用户代码中的 `NULL`。`+null` 的入口命名为小写函数式宏 `null()`（与 `nil` 对应，且不与标准 `NULL` 冲突）。

## 4. Approaches（方案选型）

### 方案 1（已选）：纯头文件宏 + 头文件内 `static inline` 辅助函数

- 公开入口由函数式宏与两个无参语句宏（`POOL_NEW`、`POOL_DRAIN`）组成，展开后转发到 `send(...)` 或一次 `oop_sugar_detail_*` `static inline` 辅助函数调用。
- 每个宏实参在展开式中只出现一次；拆箱、`nil` 判空、临时索引装箱与释放都在 `static inline` 函数体内完成（普通 C 函数调用语义天然保证参数只求值一次）。
- 零新增 `.c` 文件，`liboop` 静态库目标完全不变；宏展开即可读地等价于手写 `send`。

### 方案 2（未选）：`src/sugar/*.c` 独立 `liboop_sugar.a` 真函数库

- 放弃原因：想要大写包装名又得配大写别名宏，产生两套符号名；为了薄转发额外多维护一个静态库目标与链接依赖，而运行时行为没有任何差异。

### 纯宏直接三元判空拆箱（未选）

- 若为了完全不用 `static inline` 而写 `((r) != nil ? ... : ...)`，要么对 `send(...)` 重复求值两次（副作用与额外临时对象翻倍），要么对外部 `o` 重复求值。`static inline` 辅助函数是标准 C11 下的干净解。

### Pool 作用域宏的方案对比（已选配对语句宏）

- **类 `@autoreleasepool { ... }` 的大括号宏（未选）**：虽然写法像 ObjC，但纯 ISO C11 无法像编译器那样拦截 `return`/`goto` 自动 drain；包成大括号块会让调用者误以为拥有完整 RAII 语义（误导性格式），且需要可变参数 `__VA_ARGS__` 防花括号逗号切碎参数。
- **配对语句宏 `POOL_NEW;` / `POOL_DRAIN;`（已选）**：不伪装成语言级代码块，直截了当是一对用户手写的语句；通过固定块级局部变量名省掉用户起 pool 变量名的负担，同时利用 C 编译器自身的块作用域规则免费强制词法配对与后进先出（LIFO）。

## 5. 目录、公开头、构建与测试隔离

### 文件布局

- 新增唯一公开糖头：`include/oop_sugar/oop_sugar.h`（在独立文件夹 `include/oop_sugar/` 内）。
  - 外部只通过 `#include <oop_sugar/oop_sugar.h>` 引入；糖头内部 `#include <oop/oop.h>`，绝不包含 `<oop/oop_*.h>` 领域子头。
  - `<oop/oop.h>` 与现有任何核心头**不修改**去引用糖。
- 新增测试目录：`tests/sugar/`
  - `tests/sugar/test_main.c`：糖测试独立驱动 `main`，自带子进程测试名查找执行（供 `oop_test_expect_abort` 使用）与 `--machine` 机器可读输出支持（参照 `tests/test_main.c` 的既有驱动结构）。
  - `tests/sugar/test_*.c`：糖测试用例模块，提供 `void oop_register_sugar_*_tests(void)`，在 `tests/sugar/test_main.c` 中声明并调用。
  - 复用既有 `tests/test_harness.h` / `tests/test_harness.c`（测试文件写 `#include "test_harness.h"`，CMake 为目标加 `target_include_directories(... PRIVATE tests)`）。

### CMake 变更

- `liboop`（目标 `oop`）的 `OOP_SOURCES` 不变，仅链原有核心与 stdlib 源码。
- 新增独立可执行目标 `oop_sugar_tests`：源文件为 `tests/sugar/*.c` 加上显式列出的 `tests/test_harness.c`；链接 `oop`（不新增静态库目标）；继承与 `oop_tests` 相同的 `-Wall -Wextra -Wpedantic -Werror`；注册 `add_test(NAME oop_sugar_tests COMMAND oop_sugar_tests)`。
- 既有 `oop_tests`、`oop_demo`、`oop_bench` 行为不变；`ctest` 会同时运行 `oop_tests`、`oop_sugar_tests`、`oop_demo`。

### 契约检查器（`scripts/check_contracts.py`）与自测

- 包含白名单新增精确匹配 `<oop_sugar/oop_sugar.h>`（允许角括号或精确同名引号形式），但 **`src/` 与 `include/oop/` 下的核心源码和核心头禁止包含它**（防核心反向依赖糖；`<oop/oop.h>` 的零糖宏污染另有 `tests/test_core_header_purity.c` 编译期兜底，linter 目录禁令由 `test_check_contracts.py` 单测锁定）。`<oop/oop_*.h>` 仍然禁止外部与测试直接引用。`src/sugar` 不存在，平台宏禁令对 `include/oop_sugar/` 自然生效。
- 测试注册检查拆分为两套独立校验，各自闭环：
  - 核心套件：`tests/test_*.c`（排除 `test_main.c`）中的 `oop_register_*_tests` 必须与 `tests/test_main.c` 中的声明与调用一一对应。
  - 糖套件：`tests/sugar/test_*.c`（排除 `test_main.c`）中的 `oop_register_*_tests` 必须与 `tests/sugar/test_main.c` 中的声明与调用一一对应，且不允许糖测试定义漏进核心 `test_main.c` 后造成跨套件混淆（用测试保证：核心 main 不声明糖套件函数）。
  - `tests/sugar/` 下允许 `"test_harness.h"`（现有 `top == "tests"` 规则天然允许无路径的 `test_harness.h`，补一条自测锁定）。
- 在 `scripts/test_check_contracts.py` 中补充上述新规则的单元测试；`scripts/test_quality.py` 如受影响同步更新并通过。

## 6. 命名与映射总则

1. **通用归属原则（“父类有通用的就用通用的”）**：跨类的 `Object` 实例协议操作只在小写层提供一份（作用于任何对象，靠 `send` 动态派发自然调用子类重写），不在 `ARRAY_HASH`、`NUMBER_IS_EQUAL`、`DICT_COPY` 这类子类前缀下重复生成同义宏。大写类前缀承载**该类引入的特有选择子**以及统一的构造家族 `OBJECT_ALLOC`/`OBJECT_NEW`/`OBJECT_INIT`（“类 → 新实例”的构造动作统一走大写 `OBJECT_`，不和小写实例消息混排）。
   - `Number`、`Pointer` 的实例选择子全是通用协议的重写（`isEqual:`、`hash`、`copy`、`description`），因此小写糖已完整覆盖它们，不为它们制造空转的 `NUMBER_*` / `POINTER_*` 选择子宏。
   - `Null` 的实例方法同理被小写糖覆盖；它的特有类方法 `+null` 映射为 `null()`。
2. **选择子到宏名的机械转换**：去掉所有冒号，按原驼峰单词拆成大写下划线连接，前缀为类前缀（`OBJECT_`、`ARRAY_`、`DICT_`、`STRING_`、`POOL_`）。例如：
   - `objectAtIndex:` → `ARRAY_OBJECT_AT_INDEX`
   - `replaceObjectAtIndex:withObject:` → `ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT`
   - `setObject:forKey:` → `DICT_SET_OBJECT_FOR_KEY`
3. **参数顺序严格等于选择子参数顺序**：例如 `setObject:forKey:` 的 IMP 参数是 `args[0]=value, args[1]=key`，所以 `DICT_SET_OBJECT_FOR_KEY(dict, value, key)` **先 value 后 key**，糖层不交换顺序。
4. **参数类型与返回值**：
   - 除下标参数收 C `size_t` 外，其余参数一律为 `id`（含 `Class`、`SEL` 句柄——它们都是 `id` typedef；`responds_to` 的第二参是 `SEL`，内部已保证是运行时对象）。
   - 标量返回值与 `nil` 接收者宽容规则统一如下（ObjC 式宽容）：
     - `bool` 类返回：`nil`（含接收者为 `nil` 或底层结果意外为 `nil`）返回 `false`，否则 `unbox_bool(r)`。
     - `size_t` / `unsigned long long` / `int` 类返回：`r == nil` 时返回 `0`，否则调用对应 `unbox_*`（`count`/`length` 用 `unbox_ullong` 后转 `size_t`，`hash`/`retain_count` 用 `unbox_ullong`，`byteAt:` 用 `unbox_int`）。非 `nil` 但类型错误的返回值继续走 `unbox_*` 原有 abort，不吞错。
     - `id` 类返回：直接返回 `send` 的结果（接收者为 `nil` 时 `send` 已返回 `nil`）。
     - `void` 类返回：展开为 `((void)send(...))` 或在 `static inline void` 助手中调用后忽略结果；对 `nil` 调用时 `send` 本身即为无操作。

## 7. 完整公开符号表（共 33 个宏：21 个大写 + 12 个小写）

### 7.1 小写通用糖（12 个：11 个实例消息 + `null()`）

| 宏 | 发送的选择子 | 返回类型 | 所有权 / 说明 |
|---|---|---|---|
| `retain(o)` | `retain` | `id` | `self`（+0，refcount +1）；对 pool 调用会 abort（预期） |
| `release(o)` | `release` | `void` | 释放一个 +1；对 pool 调用会 abort（预期） |
| `autorelease(o)` | `autorelease` | `id` | `self`（+0）；无活跃 pool 时按原 IMP 规则 abort |
| `retain_count(o)` | `retainCount` | `unsigned long long` | `nil` → 0；不朽对象为 `ULLONG_MAX`；需活跃 pool |
| `copy(o)` | `copy` | `id` | **+1（调用者拥有，需 `release` 或 `autorelease`）**；`Object` 默认不支持 `copy` 会 abort |
| `description(o)` | `description` | `id` | `String*`（+0，通常 autoreleased；`String -description` 返回自身借用） |
| `hash(o)` | `hash` | `unsigned long long` | `nil` → 0；需活跃 pool |
| `equal(a, b)` | `isEqual:` | `bool` | `nil` → `false`；需活跃 pool |
| `is_kind_of(o, cls)` | `isKindOf:` | `bool` | `cls` 为 `Class`（`id`）；`nil` → `false`；需活跃 pool |
| `is_member_of(o, cls)` | `isMemberOf:` | `bool` | `cls` 为 `Class`（`id`）；`nil` → `false`；需活跃 pool |
| `responds_to(o, sel)` | `respondsToSelector:` | `bool` | 第二参 `sel` 为 `SEL`（`id`），非 `nil` 且须为 Selector，否则原 IMP abort；需活跃 pool |

`class` 与 `superclass` 不放进小写糖：动态类用现有 `object_getClass(o)`，父类用 `class_getSuperclass(...)`（对实例为 `class_getSuperclass(object_getClass(o))`），这些 C 函数本身已是直接入口。

### 7.2 大写内建类型糖（21 个，含 `POOL_NEW` 与 `POOL_DRAIN` 配对宏）

| 宏 | 发送的选择子 | 参数类型 | 返回类型 | 所有权 / 说明 |
|---|---|---|---|---|
| `OBJECT_ALLOC(cls)` | `alloc` | `cls` 为 `id`（Class） | `id` | **+1**，调用者拥有；ABSTRACT/INTERNAL/metaclass 按原规则 abort |
| `OBJECT_NEW(cls)` | `new` | `cls` 为 `id`（Class） | `id` | **+1**（`alloc`+`init`）；手动建 pool 可用 `OBJECT_NEW(AutoreleasePool)`，并用 `send(p, sel("drain"))` 结束 |
| `OBJECT_INIT(obj)` | `init` | `obj` 为 `id` | `id` | `self`（+0）；与 `OBJECT_ALLOC` 搭配使用；pool 上重复 `init` 按原 IMP 规则 abort |
| `ARRAY_COUNT(a)` | `count` | `a` 为 `id` | `size_t` | `nil` → 0；需活跃 pool |
| `ARRAY_OBJECT_AT_INDEX(a, idx)` | `objectAtIndex:` | `idx` 为 C `size_t` | `id`（元素） | +0 借用；内部临时装箱索引后立即 `release`；越界原规则 abort |
| `ARRAY_ADD_OBJECT(a, obj)` | `addObject:` | `obj` 为 `id`（非 `nil`） | `void` | 数组自行 retain 元素；`obj == nil` 按原规则 abort |
| `ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT(a, idx, obj)` | `replaceObjectAtIndex:withObject:` | `idx` 为 `size_t`，`obj` 为 `id` | `void` | 顺序 `(arr, idx, obj)`；索引临时对象内部释放 |
| `ARRAY_REMOVE_OBJECT_AT_INDEX(a, idx)` | `removeObjectAtIndex:` | `idx` 为 `size_t` | `void` | 越界原规则 abort |
| `ARRAY_REMOVE_ALL_OBJECTS(a)` | `removeAllObjects` | `a` 为 `id` | `void` | 重入安全由原 IMP 保证 |
| `ARRAY_CONTAINS_OBJECT(a, obj)` | `containsObject:` | `obj` 为 `id`（非 `nil`） | `bool` | `nil` 接收者 → `false`；需活跃 pool |
| `DICT_COUNT(d)` | `count` | `d` 为 `id` | `size_t` | `nil` → 0；需活跃 pool |
| `DICT_OBJECT_FOR_KEY(d, key)` | `objectForKey:` | `key` 为 `id` | `id`（value） | +0 借用；`key == nil` 返回 `nil` |
| `DICT_SET_OBJECT_FOR_KEY(d, value, key)` | `setObject:forKey:` | `value, key` 均为 `id` | `void` | **先 value 后 key**；字典内部 copy key、retain value；不接受 `nil` |
| `DICT_REMOVE_OBJECT_FOR_KEY(d, key)` | `removeObjectForKey:` | `key` 为 `id` | `void` | `key == nil` 为原 IMP 无操作 |
| `DICT_REMOVE_ALL_OBJECTS(d)` | `removeAllObjects` | `d` 为 `id` | `void` | 重入安全由原 IMP 保证 |
| `DICT_ALL_KEYS(d)` | `allKeys` | `d` 为 `id` | `id`（Array） | +0 autoreleased 新数组；需活跃 pool |
| `STRING_LENGTH(s)` | `length` | `s` 为 `id` | `size_t` | `nil` → 0；需活跃 pool |
| `STRING_BYTE_AT(s, idx)` | `byteAt:` | `idx` 为 C `size_t` | `int`（`0..255`） | `nil` → 0；越界/非整索引按原规则 abort；结果与索引临时对象相互独立；需活跃 pool |
| `STRING_APPEND_STRING(s, other)` | `appendString:` | `other` 为 `id` String | `void` | 支持自追加；`other` 非 String 按原规则 abort |
| `POOL_NEW` | `alloc` + `init`（发给 `AutoreleasePool`） | 无参数对象式宏，写作 `POOL_NEW;` | 语句（声明局部变量） | 在当前 `{ }` 块内声明固定名局部变量 `oop_sugar_pool_local` 并压入新 pool（栈） |
| `POOL_DRAIN` | `drain`（发给配对的 `POOL_NEW` 变量） | 无参数对象式宏，写作 `POOL_DRAIN;` | 语句（`do { ... } while (0)`） | 对配对的局部变量调 `drain`（弹出并 **销毁 pool 自身的 +1**），随后把该局部变量置为 `nil`（重复执行安全空转） |

注：`POOL_NEW` 与 `POOL_DRAIN` 是一对共享固定内部局部变量名 `oop_sugar_pool_local` 的配对宏，不能像普通表达式一样赋值或作为子表达式使用；用户代码在自己的块内不要定义同名变量 `oop_sugar_pool_local`。`null()` 是小写函数式宏，归入小写糖总数（7.1 的 11 个加 `null()` 共 12 个），在此一并给出定义以免遗漏：

| `null()` | `null`（发给 `Null` 类） | `id` | `Null` 不朽单例（+0），展开为 `send(Null, sel("null"))`（或等价的 `null_object()`，取 `send(Null, sel("null"))` 保持薄转发），可直接放进容器 |

配对使用示例与规则：

```c
id result = nil;
{
    POOL_NEW; /* 声明 oop_sugar_pool_local = alloc+init(AutoreleasePool) 并压栈 */
    id tmp = string_from_cstr("scratch"); /* +1 */
    autorelease(tmp);                     /* 或 release(tmp) */
    result = retain(tmp);                 /* +1 结果在 pool drain 后依然存活 */
    {
        POOL_NEW; /* 内层 { } 块遮蔽外层 oop_sugar_pool_local，合法且不干扰外层 pool */
        autorelease(string_from_cstr("inner only"));
        POOL_DRAIN; /* 只 drain 内层 pool，内层临时对象在此释放 */
    }
    POOL_DRAIN; /* drain 外层 pool，置局部变量为 nil */
}
return result;
```

- **词法配对由编译器强制**：`POOL_DRAIN` 引用的是 `POOL_NEW` 声明的块级局部变量，写在作用域外直接编译报错（变量未声明）；嵌套 pool 必须包在嵌套的 `{ ... }` 块内（内层块自然 shadow 外层变量，不开启 `-Wshadow`，无警告）。
- **同一作用域不要连续重复写两轮 `POOL_NEW` / `POOL_DRAIN`**：两轮若直接并列在同一个 `{ }` 块里会重复定义同名局部变量（编译期报错，不会运行期泄漏）；顺序复用请各自套一层 `{ ... }`。
- **`POOL_DRAIN` 置 `nil` 兜底**：`POOL_DRAIN` 展开为 `do { (void)send(oop_sugar_pool_local, sel("drain")); oop_sugar_pool_local = nil; } while (0)`，同一作用域重复写一次 `POOL_DRAIN` 只会对 `nil` 发消息，安全无操作，不会 use-after-free。
- **禁止提前 `return`/`goto` 跳出配对区间**：纯 C11 无法拦截 `return`。若中途 `return` 跳过 `POOL_DRAIN`，该 pool 会留在全局 pool 栈顶成为孤儿，后续外层 pool `drain` 时触发 `AutoreleasePool drain must be called on the top pool` 而 abort。要把值带出 pool 生命周期，按上面示例先 `retain`/`copy` 到外层变量，出了块再 `return`。

## 8. 关键实现细节（`include/oop_sugar/oop_sugar.h`）

- 内部 `static inline` 辅助函数统一命名为 `oop_sugar_detail_*`（**不得含连续双下划线 `__`**，C11 7.1.3 保留标识符）。这些内部辅助函数放在 `#ifndef DOXYGEN_SHOULD_SKIP_THIS` / `/** @endcond */`（或 `@cond`/`@endcond` 块）中，不进入 Doxygen 公共 API 页面，同时不被 CI 的 `WARN_AS_ERROR` 误伤。
- 所有公开宏都写完整 Doxygen 注释（`/** ... */`）：说明展开等价的选择子、参数类型（特别标注 `size_t` 原生下标 vs `id` 对象）、返回类型与 `+1`/`+0` 所有权、`nil` 行为以及 abort 条件，并带上统一的 `@defgroup sugar` 或各子组标签。
- 原生下标宏展开为对辅助函数的单次调用，示例（设计示意）：

  ```c
  #define ARRAY_OBJECT_AT_INDEX(arr, idx) \
      oop_sugar_detail_object_at_index((arr), (size_t)(idx))

  static inline id oop_sugar_detail_object_at_index(id arr, size_t index) {
      id index_number = box_ullong((unsigned long long)index);
      id result = send(arr, sel("objectAtIndex:"), index_number);
      send(index_number, sel("release"));
      return result;
  }
  ```

  - 索引装箱用 `box_ullong((unsigned long long)index)`；若调用方传负数 `-1`，`(size_t)(-1)` 变为巨大无符号值，最终触发底层越界 `oop_fatal`（确定性 abort，不静默通过）。
  - 先 `send` 再 `release(index_number)`：IMP 调用期间索引对象保持存活；`send` 返回后再释放 +1 临时对象。若 `arr` 为 `nil`，`send` 返回 `nil`，随后正常释放索引对象并返回 `nil`。
  - `ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT`、`ARRAY_REMOVE_OBJECT_AT_INDEX`、`STRING_BYTE_AT` 采用同样的“装箱 → `send` → 释放临时索引对象 → 拆箱/返回结果”辅助函数结构（`STRING_BYTE_AT` 的返回值是独立 autoreleased `Number`，与索引对象无共享关系，先释放索引再 `unbox_int` 安全）。
- `POOL_NEW` 与 `POOL_DRAIN` 的精确展开契约（均无参、对象式宏，用户调用时带分号写成 `POOL_NEW;` 与 `POOL_DRAIN;`）：

  ```c
  #define POOL_NEW id oop_sugar_pool_local = oop_sugar_detail_pool_new()

  #define POOL_DRAIN                                                                                \
      do {                                                                                          \
          (void)send(oop_sugar_pool_local, sel("drain"));                                            \
          oop_sugar_pool_local = nil;                                                               \
      } while (0)

  static inline id oop_sugar_detail_pool_new(void) {
      return send(send(AutoreleasePool, sel("alloc")), sel("init"));
  }
  ```

  `oop_sugar_detail_pool_new` 与 `POOL_DRAIN` 展开文本放在 `DOXYGEN_SHOULD_SKIP_THIS` / `@cond` 块内不展示内部变量，但公开宏本身的 Doxygen 注释要完整说明配对规则、固定变量名约束、嵌套 `{ }` 要求、二次 `POOL_DRAIN` 安全以及提前 `return`/`goto` 跳出的 abort 后果。
- 其他纯转发标量宏的 `static inline` 助手签名形如 `oop_sugar_detail_bool_or_false(id r)`、`oop_sugar_detail_ullong_or_zero(id r)`、`oop_sugar_detail_size_or_zero(id r)`、`oop_sugar_detail_int_or_zero(id r)`，只对 `send` 的结果求值一次并做 `r == nil` 兜底，宏实参全部只求值一次。
- 宏形参命名统一用 `obj`、`lhs`、`rhs`、`arr`、`dict`、`str`、`pool`、`cls`、`sel_obj`、`key`、`value`、`index` 等，参数引用一律加括号，避免与其他宏名或局部变量冲突。

## 9. 测试策略（`tests/sugar/`，独立 `oop_sugar_tests`）

所有非 abort 测试按既有规范自带顶层 pool 并在结束时 `drain`（主测试体优先直接用 `{ POOL_NEW; ... POOL_DRAIN; }` 作为真实使用路径；另单独测手动 `OBJECT_NEW(AutoreleasePool)` + `OBJECT_INIT` / `send(p, sel("drain"))` 路径）；`+1` 对象显式 `release` 或 `autorelease`。测试类名使用独立前缀（如 `TSugar...`）避免全局类名冲突。

至少覆盖：

1. **全符号等价性与原生返回**：33 个宏入口逐一覆盖；对象/标量结果与直接 `send` + `unbox` 的结果一致；`hash`/`equal`/`count`/`length`/`byteAt:` 可直接在 `if` / 算术表达式中使用；覆盖 `Number`、`Pointer`、`String`、`Array`、`Dictionary`、`Null` 对小写糖的动态派发（多态调用子类重写的 `equal`/`hash`/`description`/`copy`）；`OBJECT_ALLOC` + `OBJECT_INIT` 与 `OBJECT_NEW` 等价且返回 +1。
2. **`nil` 接收者宽容**：11 个小写带参糖与全部带参大写表达式糖分别传 `nil` 接收者，断言对象返回 `nil`、标量返回 `0`/`false`、`void` 调用无副作用且不崩溃；`OBJECT_INIT(nil)` 返回 `nil`；`equal(non_nil, nil)` 走原 IMP 语义。
3. **原生下标与零泄漏/单次求值**：循环数千次调用 `ARRAY_OBJECT_AT_INDEX(a, i++)` 和 `STRING_BYTE_AT(s, j++)`，验证 `i`/`j` 每次只加 1；用带 `dealloc` 计数或弱引用清理的对象/反复循环验证索引临时 `Number` 不泄漏（循环前后相关对象 `retain_count` 不变，且 pool `drain` 后无额外驻留）；传 `(size_t)-1` 与越界 `size_t` 索引触发预期 abort（`expects_abort = 1`）。
4. **参数顺序与值语义**：验证 `DICT_SET_OBJECT_FOR_KEY(d, value, key)` 确实存的是 `value` 对应 `key`（key 的可变字符串私拷行为与原 IMP 一致）；`ARRAY_REPLACE_OBJECT_AT_INDEX_WITH_OBJECT(arr, idx, new_obj)` 顺序正确；`equal` 对值类型按内容比较而非指针比较。
5. **所有权精确平衡**：`copy` 与 `OBJECT_ALLOC`/`OBJECT_NEW` 返回 +1（`retain_count` 校验并在用后 `release`）；`OBJECT_INIT` 返回 +0 `self`；`ARRAY_OBJECT_AT_INDEX`、`DICT_OBJECT_FOR_KEY`、`DICT_ALL_KEYS`、`description`、`null()` 返回 +0（不强求额外释放）。
6. **`POOL_NEW` / `POOL_DRAIN` 专项**：
   - 嵌套 `{ }` 作用域：用自定义带 `dealloc` 计数器的类验证内层 pool 的 autoreleased 对象在内层 `POOL_DRAIN` 立即销毁、外层对象活到外层 `POOL_DRAIN` 才销毁；
   - 同一作用域重复一次 `POOL_DRAIN`（已置 `nil`）不崩溃也不影响后续 pool 栈状态；
   - 跨块错误配对 / 作用域外 `POOL_DRAIN` 无法编译（由代码结构保证，不写成运行期测试）。
7. **预期 abort 路径（`oop_test_add(..., 1)`，全部通过 `oop_fatal` 到达 abort）**：
   - 无活跃 pool 调用 `equal` / `ARRAY_COUNT` / `hash` → 命中 `autorelease without an active pool`；
   - `release(pool)` 与 `retain(pool)` → 命中 pool 禁止 release/retain 的 abort；
   - `POOL_NEW` 后在子函数内 `return` 跳过 `POOL_DRAIN`、回到外层调用 `POOL_DRAIN` → 命中 `AutoreleasePool drain must be called on the top pool`；
   - `copy` 一个未实现 `copy` 的普通 `Object` 子类实例 → `copy not supported`；
   - `ARRAY_OBJECT_AT_INDEX` 越界、`ARRAY_ADD_OBJECT` 传 `nil` 元素 → 原选择子 abort；
   - `responds_to` 传非 Selector 的 `id` → 原选择子 abort。
7. **头文件隔离回归**：核心 `oop_tests` 源文件与 `<oop/oop.h>` 均未包含糖头；契约检查测试断言 `<oop/oop.h>` 单独包含时不存在 `ARRAY_COUNT` / `equal` 宏（可在 Python 契约自测或预处理层面验证，运行期用一个仅包含 `<oop/oop.h>` 的核心测试文件编译通过即可）。

## 10. 需要同步更新的非 runtime 文件清单

- `CMakeLists.txt`：新增 `oop_sugar_tests` 目标与 `add_test`（保留全部 C11/警告旗标约束供契约检查匹配）。
- `scripts/check_contracts.py` 与 `scripts/test_check_contracts.py`：见第 5 节。
- `scripts/quality.py`：帮助文本里 `test` 命令说明由 `(oop_tests + oop_demo)` 更新为包含 `oop_sugar_tests`（实际 `ctest` 自动运行所有已注册测试）；`pre-push` 的构建与 `ctest` 步骤无需改逻辑。`scripts/run.ps1` / `scripts/run.sh` 默认仍跑 `oop_tests` 即可（属于开发便利用脚本，不作为测试契约；如支持可选目标名参数则属加分项，不强求）。
- `docs/Doxyfile`：`INPUT` 增加 `include/oop_sugar`（`RECURSIVE = NO`，`oop_sugar.h` 直接位于该目录，可被收进）。
- `docs/api/sugar.md`（新建，`api_` 前缀标签，如 `# Sugar 语法糖 {#api_sugar}`）：完整映射表、`nil` 宽容规则、下标自动装箱释放规则、pool 前提与 `POOL_NEW` / `POOL_DRAIN` 配对规则（含固定局部变量名 `oop_sugar_pool_local`、嵌套 `{ }` 要求、禁止提前 `return`/`goto` 跳出）；在 `docs/api/mainpage.md` 加链接。注意文档中的 `NULL`/`null()` 说明。
- 主设计文档 `docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md`：修订第 12 节（约 736 行）“公开宏仅限 `nil`、`sel`、`box`/`unbox_as`”的限制——核心头 `<oop/oop.h>` 仍保持仅限既有薄糖宏，新增例外允许独立可选头 `<oop_sugar/oop_sugar.h>` 提供本文档定义的薄糖宏，且核心实现不依赖糖。
- `AGENTS.md`：更新硬约束中关于公开宏与头文件的条款、目录职责（`include/oop_sugar/` 与 `tests/sugar/`）、`ctest` 包含的三个测试入口、契约 linter 的双套件测试注册规则。
- `README.md` 与 `README_zh.md`：增加语法糖小节（可选 `#include <oop_sugar/oop_sugar.h>`、前后对比示例、`POOL_NEW`/`POOL_DRAIN` 用法与限制、pool 前提与 `null()` 命名说明）。

## 11. 验收门禁

- `cmake --build build` 零警告（含 `oop`、`oop_tests`、`oop_sugar_tests`、`oop_demo`、`oop_bench`）。
- `ctest --test-dir build --output-on-failure` 三个测试全部通过（`oop_tests`、`oop_sugar_tests`、`oop_demo`）。
- `python scripts/check_contracts.py`、`python scripts/test_check_contracts.py`、`python scripts/test_quality.py` 通过。
- `python scripts/quality.py format-check`、`lint`、`contracts` 通过；完整 `python scripts/quality.py pre-push` 通过。
- 若本机有 Doxygen，`docs` 目标以 `WARN_AS_ERROR = YES` 构建通过。
