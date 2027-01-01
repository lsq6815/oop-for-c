# OOP for C

一个纯 C、纯 runtime 的面向对象框架，作为学习项目构建。对象模型的全部内容——类、元类、方法、字段/属性、消息派发和手动引用计数——都在标准 C11 运行时里构造和运作。用户代码不需要手写 struct 或 vtable 来定义类；类通过运行时原语组装。

English README: [README.md](README.md)。

## 特性

- **自洽的对象模型**：每个对象都有类，每个类本身也是对象、是元类的实例。完整的 `isa` / `superclass` 链都在（`Object` → `ObjectMeta`、元类链、根元类的父类是根类），支持实例方法、类方法和 `sendSuper`。
- **运行时建类**：`class_create`、`class_addProperty`、`class_addMethod`、`class_addClassMethod`、`class_replaceMethod`、`class_finalize`。类在实例化前定型：计算实例大小和字段偏移，并检查抽象类要求。字段只能在定型前添加；方法随时可以新增或替换，对已有实例立即生效。
- **方法和字段都是运行时对象**：`Selector`、`Method`、`Property` 各自是类，也有自己的实例。`Property` 就是字段：它保存修饰、存储槽偏移，以及自动生成的 getter/setter 两个 `Method`。没有独立的 ivar 对象，也不直接暴露字段；getter/setter 就是普通方法，走 `send`。
- **统一消息入口**：`send(receiver, selector, ...)` 只接收和返回对象。原生值用 `box_*` / `unbox_*`（Number）、`box_ptr` / `unbox_ptr`（Pointer）、`string_from_*`（String）装箱、拆箱；对于上述数值与 `void *` 共 12 种类型，也可使用纯 C11 `_Generic` 糖宏 `box(v)` 和 `unbox_as(T, obj)`（字符串仍走 `string_from_*` / `string_cstr`）。
- **完整的 MRC**：`retain` / `release` / `autorelease`、`retainCount`、可嵌套的 `AutoreleasePool`，以及 strong / weak / copy / assign 属性修饰、weak 自动置 nil、返回值所有权约定。`alloc` / `new` / `copy` / `mutableCopy` 默认返回 +1，其余方法返回 +0；最终的所有权标志记录在每个 `Method` 对象上，注册时可显式覆盖。
- **基础类库**：`Object`、`ObjectMeta`、抽象类 `Value`、`Number`、`Pointer`、`Null`（把 `nil` 装箱以便放入容器）、`String`、`Array`、`Dictionary`、`AutoreleasePool`，以及内部描述类 `Selector`、`Method`、`Property`。
- **失败即终止**：违反运行时契约时向 `stderr` 打印 `oop: ...` 诊断并 `abort()`。给 `nil` 发消息返回 `nil`；找不到选择器则终止。

## 快速开始

要求：ISO C11 编译器（在 Windows/MinGW 上用 GCC 15.2 验证过）、CMake 3.20+，可选 Ninja。

```sh
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/oop_demo_core.exe    # 纯核心版示例；POSIX 上为 ./build/oop_demo_core
./build/oop_demo_sugar.exe   # 糖版对照示例；POSIX 上为 ./build/oop_demo_sugar
```

没有 Ninja 时去掉 `-G Ninja -DCMAKE_C_COMPILER=gcc`，使用默认 CMake 生成器即可。所有目标都按 C11、`-Wall -Wextra -Wpedantic -Werror` 编译，并关闭编译器扩展。

仓库提供两个**逐节镜像**的示例程序，演示内容与运行输出一致（仅 `0x...` 地址不同）：**`oop_demo_core`**（`examples/person_core_demo.c`，只用 `<oop/oop.h>`）和 **`oop_demo_sugar`**（`examples/person_sugar_demo.c`，使用 `<oop_sugar/oop_sugar.h>`）。两者都在运行时组装 `Animal` / `Person` 继承、演示 strong/weak/copy 属性、`sendSuper`、类方法与元类、weak 引用自动变 `nil`、装箱拆箱、容器、嵌套 autorelease pool 和 dealloc 顺序。糖版在有糖的地方换成宏、在糖不覆盖的地方（如建类、`sendSuper`、属性 getter/setter、自定义选择子）故意保留原生写法，直接 diff 两份文件就能看出糖到底省了哪些字：

```sh
git diff --no-index examples/person_core_demo.c examples/person_sugar_demo.c
```

## 格式化运行脚本

C 可执行文件刻意保持纯 C11、不依赖平台 API，因此只输出纯文本。仓库自带运行脚本会用 `--machine`（稳定的 Tab 分隔协议）运行测试/基准，解析结果后用 ANSI 颜色和加粗重新输出：

```sh
./scripts/run.sh test          # Bash：Debug 构建并格式化运行 oop_tests
./scripts/run.sh bench         # Bash：Release 构建并格式化运行 oop_bench
```

```powershell
powershell -File scripts/run.ps1 test
powershell -File scripts/run.ps1 bench
```

两个脚本都支持 `--no-color` / `-NoColor`（以及强制上色的 `--color` / `-Color`）；输出被重定向或设置了 `NO_COLOR` 时也会自动关闭颜色。基准耗时会在 `ns`、`us`、`ms`、`s` 之间自动换算，并按单位使用不同颜色（青、绿、黄、品红）。脚本返回底层测试/基准的退出码。不带 `--machine` 时，`oop_tests` 和 `oop_bench` 仍保持原来的可读纯文本输出，CTest 继续使用该模式。

## 代码质量与 Git hooks

仓库内置统一的质量检查链，把纯 C11、公开头边界和测试注册等约定变成机器门禁（检查脚本只用 Python 标准库，C 库本身不依赖 Python）。

前置依赖：
- Python 3、`pre-commit`（`python -m pip install pre-commit` 或 `scoop install python` 后安装）。
- LLVM 23（`clang-format` 和 `clang-tidy`）。Windows 上可直接用 Scoop 安装 MinGW 原生版：`scoop install mingw-mstorsjo-llvm-ucrt`。**装完 LLVM 后请重开终端刷新 `PATH`**；也可通过环境变量 `CLANG_FORMAT` / `CLANG_TIDY` 指定二进制路径或命令名。

一次性安装本地 Git hooks（自动同时安装 `pre-commit` 和 `pre-push`，纯本地 `repo: local` 配置，不克隆外部 hook 仓库）：

```sh
pre-commit install
```

- `git commit` 时（快检改动文件，通常几秒内完成，不自动改写文件）：检查改动 `.c/.h` 的 `clang-format` 格式、项目契约规则，以及文本行尾空白/末尾换行。若格式检查失败，运行 `python scripts/quality.py format` 写回格式化后重新 `git add`。
- `git push` 前（全量、任一步失败即短路）：全量卫生检查、契约检查、`clang-format` 检查、并发 `clang-tidy`，随后完整 CMake Debug 构建与 `ctest`（包含 `oop_tests`、`oop_sugar_tests`、`oop_demo_core` 和 `oop_demo_sugar`）。
- 特殊紧急情况可用 `git commit --no-verify` / `git push --no-verify` 临时跳过，CI 仍会全量兜底。

日常手动命令（也可使用 CMake target）：

| 命令 | 作用 | 对应 CMake target |
|---|---|---|
| `python scripts/quality.py format` | 写回格式化所有跟踪的 `.c/.h` | `cmake --build build --target format` |
| `python scripts/quality.py format-check` | 只检查格式不改文件 | `cmake --build build --target format-check` |
| `python scripts/quality.py lint` | 并发运行全量 `clang-tidy`（告警即失败） | `cmake --build build --target lint` |
| `python scripts/quality.py contracts` | 检查头白名单/公开头边界/禁扩展与平台宏/测试注册等 | `cmake --build build --target check-contracts` |
| `python scripts/quality.py pre-push` | 本地跑一遍完整推送前门禁 | — |

项目契约规则（`scripts/check_contracts.py`）与 AGENTS.md 硬约束一致：仅允许 ISO C11 标准头（明确禁 `<threads.h>`、`<stdatomic.h>`）和公共头 `oop/oop.h`；`tests/`、`bench/`、`examples/` 不得包含 `oop_internal.h` 或越界路径头；禁止 GNU/C23 扩展（`typeof`、`__attribute__`、`__int128`、`##__VA_ARGS__` 等）；`src/` 与 `include/` 禁止 `_WIN32`/`__linux__` 等平台宏；所有 `oop_register_*_tests` 必须在 `test_main.c` 声明并调用。契约 linter 与 `quality.py` 的脚本自测命令为 `python scripts/test_check_contracts.py` 和 `python scripts/test_quality.py`。

`.clang-tidy` 与 `.clang-format` 的规则例外及少数带理由的单行 `NOLINTNEXTLINE`（须保持整行不超过 100 列，避免被格式化折行后失效）都在配置文件和源码中有注释说明。GitHub Actions（`.github/workflows/quality.yml`）在推送/PR 上运行同一套 LLVM 23 lint 门禁，并在 Ubuntu + Windows 上用 Ninja + GCC 跑 `ctest`。

## 性能基准

`oop_bench` 用自写的 C11 基准驱动测量运行时性能：每个用例先预热，自动校准到单次采样约 100 ms，采样 3 次后取中位数，输出 `ns/op` 和 `Mops/s`。性能数据只在优化构建下有参考意义，请使用 Release 配置：

```sh
cmake -S . -B build-release -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
./build-release/oop_bench.exe    # POSIX 上为 ./build-release/oop_bench
```

基准分为五组（核心四组只使用 `<oop/oop.h>` 保持纯净基线，不用糖改写）：

- **Core API**：装箱/拆箱、指针装箱和 C 字符串桥接等直接 C 函数入口。
- **Runtime**：`send` 派发、属性访问、对象生命周期、retain/release、自动释放池和方法查找。
- **工具类**：`String`、`Array`、`Dictionary` 各自的常用操作。
- **复合场景**：完全通过 `Array` 操作对 `Number` 手写选择排序、基于 `Dictionary` 的小型 FIFO 缓存、对象图构造与释放、重复字符串拼接。
- **Sugar comparison**（`bench/bench_sugar.c`）：4 对相邻的 raw-vs-糖成对用例（共 8 条）。第一对（`retain+release`）两边都不用 pool，第 2、3 对（`array count`、`array contains`）用完全相同的 pool 排空节奏，一起验证糖的展开开销与手写 `send`（加手动 `unbox`）是否等价；第四对**刻意**对比预装箱 `Number` 索引的 `objectAtIndex:` 和传原生 `size_t` 下标的 `ARRAY_OBJECT_AT_INDEX`（后者每次调用内部都会装箱并立即释放一个临时 `Number`）——这一对糖版更高的 ns/op 量化的是**原生下标便利的装箱成本**，而不是消息派发变慢。

每个用例在计时前都会先做正确性校验。`oop_bench` 是独立可执行文件，不注册到 CTest。

## 一个小例子

```c
#include <oop/oop.h>
#include <stdio.h>

static id Person_greet(id self, Method cmd, const id *args, size_t argc) {
    (void)cmd; (void)args; (void)argc;
    id name = send(self, sel("name"));          /* getter：借出的 String */
    id out = string_from_cstr("Hello, ");        /* +1，归本方法所有 */
    id mark = string_from_cstr("!");             /* +1 */
    send(out, sel("appendString:"), name);
    send(out, sel("appendString:"), mark);
    send(mark, sel("release"));                  /* 释放自己的 +1 */
    return send(out, sel("autorelease"));        /* 以 +0 返回 */
}

int main(void) {
    oop_runtime_init();
    id pool = send(send(AutoreleasePool, sel("alloc")), sel("init"));

    Class Person = class_create("Person", Object);
    class_addProperty(Person, "name", OOP_PROP_STRONG); /* 生成 name / setName: */
    class_addMethod(Person, sel("greet"), Person_greet, OOP_OWNERSHIP_AUTO);
    class_finalize(Person);

    id p = send(Person, sel("new"));             /* +1 */
    id alice = string_from_cstr("Alice");        /* +1 */
    send(p, sel("setName:"), alice);             /* setter 自己 retain 一份 */
    send(alice, sel("release"));                 /* 调用者仍须释放自己的 +1 */

    id msg = send(p, sel("greet"));              /* +0，autorelease 过 */
    printf("%s\n", string_cstr(msg));

    send(p, sel("release"));
    send(pool, sel("drain"));
    return 0;
}
```

完整示例见镜像对照文件 [examples/person_core_demo.c](examples/person_core_demo.c)（纯核心版）与 [examples/person_sugar_demo.c](examples/person_sugar_demo.c)（糖版）。

## 类是怎么组装的

1. `class_create(name, superclass)` 创建类及其元类。
2. 定型前调用 `class_addProperty(cls, name, attrs)` 添加字段：分配存储槽，生成名为 `name` 的 getter 和名为 `setName:` 的 setter，并作为普通 `Method` 对象注册。`attrs` 必须是 `OOP_PROP_STRONG`、`OOP_PROP_WEAK`、`OOP_PROP_COPY`、`OOP_PROP_ASSIGN` 之一。
3. `class_addMethod` / `class_addClassMethod` / `class_replaceMethod` 安装方法。方法实现的签名统一为 `id (*)(id self, Method cmd, const id *args, size_t argc)`。
4. `class_finalize(cls)` 计算实例布局，并检查抽象类的具体子类是否实现了必须的选择器。对未定型的类调用 `alloc` 会自动触发定型。

定型后不能再加字段，但方法仍可新增或替换，已有实例立即生效。运行时没有方法缓存，每次查找都沿类（或元类）链线性进行。

## 需要知道的运行时规则

- **只传对象**：`send` 的参数和返回值都是对象（`id` 或其 typedef 别名）。参数个数由选择器的冒号数决定（`setName:` 一个参数，`setObject:forKey:` 两个）。原生值手动装箱。
- **所有权**：选择器第一个词**恰好**是 `alloc`、`new`、`copy`、`mutableCopy` 的方法默认返回 +1（调用者拥有一份引用）；其他方法返回 +0（借出或 autorelease）。`box_*`、`box(v)`、`string_from_*`、容器的 `copy`、`alloc`/`new` 产生 +1 对象。把 +1 对象传给 setter 或容器**不会**转移调用者的 +1：被调方自己 retain 或 copy，调用者仍须释放自己那一份。
- **自动释放池**：会创建并返回 +0 新对象的方法（如 `isEqual:`、`hash`、`description`、`allKeys`）在返回前对结果 autorelease，因此调用时需要活跃的 `AutoreleasePool`。池可以嵌套，按后进先出顺序 drain。池必须用 `alloc` + `init`（或 `new`）创建，用 `drain` 结束，`drain` 同时释放池自身。
- **弱引用**：`weak` 是属性修饰：setter 不 retain；目标销毁时字段自动变成 `nil`。持有者 `dealloc` 时会把自己的弱槽从目标链表上摘除。
- **失败处理**：找不到选择器、非法属性/方法操作、索引越界、参数类型不符、过度释放、池误用等都会打印 `oop:` 诊断并中止。没有异常机制，也没有错误码返回。

## 可选语法糖

日常发消息可以用一层**独立的纯头文件语法糖**：`<oop_sugar/oop_sugar.h>`（位于 `include/oop_sugar/oop_sugar.h`）。它**不会**被 `<oop/oop.h>` 包含，也完全不改动核心 runtime——每个宏都只是 `send` 或现有 C 入口的薄包装，MRC 所有权语义与手写 `send` 完全一致。

总共 33 个宏，分两层：

- **小写通用糖**：`retain`、`release`、`autorelease`、`retain_count`、`copy`、`description`、`hash`、`equal`、`is_kind_of`、`is_member_of`、`responds_to`，以及 `Null` 单例入口 `null()`（不用 `NULL()` 是为了避开 `<stddef.h>` 的标准宏 `NULL`）。
- **大写内建选择子映射**：严格按真实选择子单词命名（`OBJECT_ALLOC`、`OBJECT_NEW`、`OBJECT_INIT`、`ARRAY_*`、`DICT_*`、`STRING_*`），外加配对的池语句宏 `POOL_NEW` 与 `POOL_DRAIN`。

谓词直接返回 C 的 `bool`，计数/长度返回 `size_t`（`hash` 和 `retain_count` 返回 `unsigned long long`）。下标参数（如 `ARRAY_OBJECT_AT_INDEX`、`STRING_BYTE_AT`）直接收原生 C 的 `size_t`，糖内部自动装箱并在调用后立即 `release` 临时索引对象（既不泄漏 +1，也不往 pool 里攒垃圾）。多参数宏的参数顺序严格跟选择子一致——注意 `DICT_SET_OBJECT_FOR_KEY(dict, value, key)` 是**先 value 后 key**。

```c
#include <oop/oop.h>
#include <oop_sugar/oop_sugar.h>

/* 原生写法： */
send(arr, sel("addObject:"), item);
id elem = send(arr, sel("objectAtIndex:"), box_int(0)); /* box_int 是 +1，还得手动 release */

/* 用糖（需处于活跃 pool 内）： */
ARRAY_ADD_OBJECT(arr, item);
id elem2 = ARRAY_OBJECT_AT_INDEX(arr, 0); /* 原生 size_t 下标，内部装箱用完即释放 */
if (equal(elem2, item)) {                 /* 直接拿到 C bool，无需 unbox */
    /* ... */
}

/* Dictionary 参数顺序与选择子一致：先 value 后 key */
DICT_SET_OBJECT_FOR_KEY(dict, item, key);
id found = DICT_OBJECT_FOR_KEY(dict, key); /* +0 借用引用 */
(void)found;
```

用 `POOL_NEW;` / `POOL_DRAIN;` 建池不用自己想 pool 变量名；要把结果带出池生命周期时，用 `retain`/`copy` 保留到外层变量即可（这里用 `copy` 返回 +1 独立对象）：

```c
id make_greeting(void) {
    id result = nil;
    {
        POOL_NEW;
        id prefix = string_from_cstr("Hello, "); /* +1 */
        autorelease(prefix);                     /* 交给当前池接管 +1 */
        id name = string_from_cstr("Ada");       /* +1 */
        autorelease(name);

        id text = copy(prefix); /* +1 独立 String */
        STRING_APPEND_STRING(text, name);
        result = text; /* 保留这份 +1，池 drain 后依然有效 */
        POOL_DRAIN;
    }
    return result; /* 调用方拿到 +1 结果，用完自行 release */
}
```

使用糖之前记住三条规则：

1. **非 `nil` 标量调用需要活跃 pool。** 标量糖（`equal`、`hash`、`ARRAY_COUNT`、`STRING_LENGTH` 等）底层的选择子内部会 autorelease 一个装箱 `Number`，因此对非 `nil` 接收者调用时必须有活跃 `AutoreleasePool`。`nil` 接收者不会执行 IMP，无需 pool 也会安全返回 `nil` / `0` / `false`。
2. **池宏成对且同作用域。** `POOL_NEW;` 和 `POOL_DRAIN;` 写在同一个 `{ ... }` 块里配对；嵌套池各自套一层 `{ ... }`，顺序的多个池也各套一层块。同一作用域多写一次 `POOL_DRAIN;` 是安全空操作（局部句柄已被置为 `nil`）。
3. **不要在 `POOL_NEW;` 与 `POOL_DRAIN;` 之间用 `return` 或 `goto` 跳出块。** 纯 ISO C11 宏无法拦截提前返回；跳过 `POOL_DRAIN` 会把池留在栈顶，之后外层池 `drain` 时会触发 `oop_fatal` 中止。

完整 33 个宏的对照表见 `docs/api/sugar.md`（Doxygen 站点中的 `api_sugar` 页面）和中文设计文档 `docs/superpowers/specs/2027-01-01-oop-sugar-design.md`。

## API 文档

项目使用 [Doxygen](https://www.doxygen.com/) 生成 API 文档站，并在每次推送到 `main` 且涉及头文件或文档改动时自动发布到 GitHub Pages：**https://lsq6815.github.io/oop-for-c/**（Pull Request 只做文档构建校验，不部署）。文档内容为英文。

文档站包含两部分：

- **C 运行时 API**：来自 `include/oop/` 下公开领域头里的 Doxygen 注释（统一由 `include/oop/oop.h` 包含导出），按模块分组（类型、建类与定型、选择器、方法、属性、消息派发、装箱、值入口）。
- **内置类 Selector 手册**：`docs/api/` 下的 Markdown 页面，收进同一个 Doxygen 站点导航。因为 `addObject:`、`setObject:forKey:` 等内置方法是通过 `send` 选择器调用的，Doxygen 扫描 C 函数原型看不到它们，所以精确的选择器字符串、`args` 顺序、+1/+0 所有权和 abort 条件都在这部分里查。

本地生成（需要安装 `doxygen`；图表需要 `graphviz` 的 `dot`）：

```sh
python scripts/quality.py docs
# 或者（CMake 配置时找到了 Doxygen）：
cmake --build build --target docs
```

生成结果在 `build/docs/html/index.html`（位于 `build/` 内，不会提交进 git）。`docs/Doxyfile` 开启了 `WARN_IF_UNDOCUMENTED = YES` 和 `WARN_AS_ERROR = YES`，漏写公开符号注释或出现断链会直接报错。可用 `DOXYGEN` 环境变量指定 `doxygen` 可执行文件路径。CI（`.github/workflows/docs.yml`）会检查文档可构建；本地 `pre-commit` / `pre-push` 钩子不强制跑文档，方便没装 Doxygen 的环境正常提交。

## 仓库结构

| 路径 | 内容 |
|---|---|
| `include/oop/oop.h` | 核心伞头（umbrella header，`<oop/oop.h>`），统一引入下面的领域子头，绝不包含语法糖 |
| `include/oop_sugar/oop_sugar.h` | 可选独立语法糖头（`<oop_sugar/oop_sugar.h>`）——33 个基于 `send` 与现有 C 入口的薄宏 |
| `tests/sugar/` | 独立的语法糖测试套件（独立 `test_main.c` 与模块），单独编译为 `oop_sugar_tests` |
| `include/oop/oop_types.h`、`oop_class.h`、`oop_method.h`、`oop_property.h`、`oop_message.h`、`oop_value.h` | 按领域拆分的公开声明子头（类型/IMP/常量、类与生命周期、选择器与方法、属性、`send`、装箱与 String 入口），均含 Doxygen 注释；由 `oop.h` 包含，外部不直接包含 |
| `docs/Doxyfile` | Doxygen 配置：输出到 `build/docs/html`，警告视为错误 |
| `docs/api/` | 收进 Doxygen 站点的英文 selector 手册与 MRC/内存规则页面 |
| `src/oop_internal.h` | `src/core/` 与 `src/stdlib/` 共享的私有结构体与内部函数声明 |
| `src/core/` | OOP 运行时核心：`runtime.c`、`send.c`、`object.c`、`autorelease_pool.c` |
| `src/stdlib/` | 内置值类型与容器：`boxing.c`、`number.c`、`pointer.c`、`null.c`、`string.c`、`array.c`、`dictionary.c` |
| `tests/` | 自写测试驱动、100+ 个测试用例（含“预期中止”的子进程用例）和独立黑盒 QA 套件 |
| `bench/` | 自写 C11 基准驱动、纯核心基准（`bench_core.c`、`bench_runtime.c`、`bench_utility.c`、`bench_composite.c`）和糖对照基准（`bench_sugar.c`） |
| `examples/person_core_demo.c` | 纯核心端到端示例（只用 `<oop/oop.h>`，目标 `oop_demo_core`） |
| `examples/person_sugar_demo.c` | 逐节镜像的糖版示例（使用 `<oop_sugar/oop_sugar.h>`，目标 `oop_demo_sugar`） |
| `scripts/` | Bash 与 PowerShell 运行脚本：构建、以 `--machine` 运行并格式化测试/基准输出 |
| `docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md` | 完整设计文档 |
| `docs/superpowers/plans/2026-12-31-oop-c-runtime.md` | 实现计划与任务说明 |
| `CMakeLists.txt` | 构建 `oop`、`oop_tests`、`oop_sugar_tests`、`oop_demo_core`、`oop_demo_sugar`、`oop_bench` |
| `AGENTS.md` | 给在本仓库工作的编码 agent 的规则 |
| `README.md` | 英文 README |

## 设计说明与限制

- **第一版范围**：单线程运行时（无原子操作、无锁）；只用 C11 标准库；不用编译器扩展或平台 API；无第三方依赖。
- **明确的非目标**：异常、动态方法解析/转发、ARC、不可变/可变两套容器、Unicode 码点或字素簇索引（String 是末尾带 NUL 的字节串，UTF-8 原样透传），以及声明式类定义表或必需的宏 DSL（仅提供可选的消息包装糖头 `<oop_sugar/oop_sugar.h>`）。
- **手动内存管理**：强引用环会泄漏，需要用 weak 字段或手动断开。`Property` 中的 strong/copy 字段由 `Object` 的 `dealloc` 自动释放；自定义 `dealloc` 必须调用父类（`sendSuper(self, cmd, sel("dealloc"))`）。
- **重入语义**：`Array`/`Dictionary` 会调用用户回调的只读操作（`isEqual:`、`hash`、`description`、`copy`）先对元素/条目做带 retain 的快照，因此回调中可以安全地修改容器，结果反映调用开始时的状态。Dictionary 的查找/修改类方法若在键回调期间检测到同一字典被重入修改，会以 `oop:` 诊断明确中止。
- **文档语言**：设计文档和实现计划使用中文；代码和标识符使用英文。`README_zh.md` 是本文档的中文版。
