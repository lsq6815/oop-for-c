# Demo Pair and Sugar Comparison Benchmark Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ship a side-by-side mirror pair of example programs (`oop_demo_core` / `oop_demo_sugar`) and an additional `Sugar comparison` benchmark group comparing raw `send` idioms against sugar macros without touching core runtime or existing core benchmarks.

**Architecture:** Pure-core example is renamed via `git mv` to `examples/person_core_demo.c`; a hand-mirrored sugar example `examples/person_sugar_demo.c` compiles to `oop_demo_sugar`, and both are CTest tests whose stdout matches byte-for-byte after hex-address normalization. Existing `bench/bench_{core,runtime,utility,composite}.c` remain untouched; a new `OOP_BENCH_GROUP_SUGAR` group backed by `bench/bench_sugar.c` adds 4 raw-vs-sugar case pairs (8 cases), each with a harness `verify` callback.

**Tech Stack:** ISO C11 (`-Wall -Wextra -Wpedantic -Werror`), CMake/Ninja/MinGW GCC, Python 3 stdlib verification scripts, LLVM `clang-format`/`clang-tidy`, Doxygen (`WARN_AS_ERROR = YES`).

**Spec:** `docs/superpowers/specs/2027-01-02-demo-pair-and-sugar-bench-design.md`

## Global Constraints

- 核心 runtime（`src/core`、`src/stdlib`、`src/oop_internal.h`、`include/oop`）与 `<oop_sugar/oop_sugar.h>` 实现零改动。
- 现有 4 个核心基准文件 `bench/bench_{core,runtime,utility,composite}.c` 代码零改动；纯核心示例保持只包含 `<oop/oop.h>` 与 `<stdio.h>`。
- 纯 C11、无平台宏、无 `##__VA_ARGS__`/`__VA_OPT__`、无可变参数宏；`examples/` 不用引号本地头；`bench/` 只用 `"bench_harness.h"` 一个引号本地头。
- MRC 平衡：`+1`（`box_*`、`string_from_cstr`、`copy`、`OBJECT_ALLOC`/`OBJECT_NEW`）显式 `release` 或 `autorelease`；`POOL_NEW`/`POOL_DRAIN` 在同一 `{ ... }` 块内配对，嵌套池用嵌套 `{ ... }` 块，块内绝不提前 `return`/`goto` 跳出配对区间；`DICT_SET_OBJECT_FOR_KEY(dict, value, key)` 先 value 后 key。
- 工具链 PATH（PowerShell）：`$env:PATH = "C:\Users\24238\scoop\apps\mingw\current\bin;C:\Users\24238\scoop\apps\mingw-mstorsjo-llvm-ucrt\current\bin;C:\Users\24238\scoop\apps\doxygen\current\bin;" + $env:PATH`。
- `quality.py` 默认按 `git ls-files` 扫描文件，提交前新文件先 `git add`（或显式传路径给 `format`/`lint`），改动 C/H 先跑 `python scripts/quality.py format <paths...>`。
- 当前分支 `feat/demo-pair-and-sugar-bench`（基线 `main` = `8130f7f`）；用户已明确授权：执行完成后本地合并回 `main`（不推远端）。

## Review Focus

1. **示例输出与生命周期等价**：糖版替换为 `POOL_NEW`/`POOL_DRAIN` 或 `release` 后不能改变对象存活窗口与 `[dealloc]` 打印顺序；stdout（`0x[0-9a-fA-F]+` 归一化为 `0xADDR` 后）必须与核心版逐字节一致（Task 1 Python 比对脚本锁定）。
2. **糖版示范真实边界且不引入 MRC 反例**：字典宏参数先 value 后 key；不能出现给已释放对象发消息、向数组塞 `nil`（用 `null()`）、或非 `size_t` 下标误用（Task 1 CTest 运行两 demo + diff 审读锁定）。
3. **成对基准控制变量**：raw 与 sugar 同对用例的 pool 创建/排空节奏、操作次数与观测累加逻辑一致；每条 `verify` 独立验证真实结果且 `oop_bench` 汇总 `0 failed`（Task 2 运行 `oop_bench` 锁定）。
4. **harness 枚举与组名兼容**：新增枚举追加在末尾，旧枚举值 0–3 不变；`group_title` 对旧 4 组返回字符串逐字不变，新组为 `"Sugar comparison"`；总用例数 42（34 旧 + 8 新）≤ 128；runner 脚本与 CI 无需改动（Task 2 运行普通与 `--machine` 模式检查 `OOP_BENCH_GROUP` 标签锁定）。
5. **零残留旧引用**：除明确不改的历史计划 `docs/superpowers/plans/2026-12-31-oop-c-runtime.md` 和已提交历史外，仓库现行文件（CMake、README、AGENTS、主设计文档、`scripts/quality.py`）不残留指向旧 `person_demo.c` 或已删除 `oop_demo` 目标的指引（Task 3 全仓 grep 检查锁定）。

---

### Task 1: 成对镜像示例（`person_core_demo.c` 与 `person_sugar_demo.c`）

**Files:**
- Rename: `examples/person_demo.c` → `examples/person_core_demo.c`（`git mv`）
- Create: `examples/person_sugar_demo.c`
- Modify: `CMakeLists.txt`

**Interfaces:**
- Consumes: `<oop/oop.h>` 与 `<oop_sugar/oop_sugar.h>` 的全部公开宏（33 个糖宏已存在于基线）。
- Produces: CMake 可执行目标 `oop_demo_core`（源 `examples/person_core_demo.c`）与 `oop_demo_sugar`（源 `examples/person_sugar_demo.c`），CTest 测试 `oop_demo_core` 与 `oop_demo_sugar`；两者退出码 0 且归一化 stdout 完全一致。

- [ ] **Step 1: `git mv` 核心示例、改 CMake 并验证 RED**

- `git mv examples/person_demo.c examples/person_core_demo.c`。只更新该文件顶部块注释：说明它是纯核心版（只含 `<oop/oop.h>`），糖版对照为 `person_sugar_demo.c`，目标名 `oop_demo_core`；不改任何 C 语句（保持 stdout 与基线完全一致）。
- `CMakeLists.txt`：把 `if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/person_demo.c") ... endif()` 整块替换为两个明确目标 `oop_demo_core` 和 `oop_demo_sugar`，各自 `add_executable`、`target_link_libraries(... PRIVATE oop)`、GNU/Clang `-Wall -Wextra -Wpedantic -Werror`、`add_test(NAME ... COMMAND ...)`。
- 此时 `examples/person_sugar_demo.c` 尚不存在，先创建空占位或直接配置构建验证失败（用占位空文件让 CMake 配置通过但编译链接失败）：
  Run: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug; cmake --build build --target oop_demo_core`
  Expected: `oop_demo_core` 构建通过（核心版改名后行为不变）。再运行 `cmake --build build` 预期因 `person_sugar_demo.c` 缺失而失败（RED 确认新目标确实接入了新文件）。

- [ ] **Step 2: 编写镜像糖版 `examples/person_sugar_demo.c` 转绿**

以 `examples/person_core_demo.c` 为蓝本逐节改写（保持 9 个 `print_section` 标题与顺序、所有 `printf` 格式与实参取值顺序、`Animal`/`Person` 类结构与 IMP 不变）：
- 头部包含 `<oop/oop.h>`、`<oop_sugar/oop_sugar.h>`、`<stdio.h>`；头注释写明本文件为糖版、纯核心版见 `person_core_demo.c`，以及对比命令 `git diff --no-index examples/person_core_demo.c examples/person_sugar_demo.c`。可以删除仅为手动池/字符串拼接存在的局部助手 `make_pool`/`ar`/`append_cstr`（改用糖），或保留同名小助手但内部改用糖（为了让 diff 干净直观，推荐用 `POOL_NEW`/`POOL_DRAIN` 后直接内联清晰的字符串拼接糖辅助函数 `append_cstr` 内部用 `autorelease(string_from_cstr(text))` 或显式 `release` 平衡 MRC）。
- 替换映射遵循设计文档第 4 节：
  - 池：外层池在 `main` 里用 `POOL_NEW;` 开始、结尾 `POOL_DRAIN;`；第 8 节内层池用嵌套 `{ POOL_NEW; ... POOL_DRAIN; }` 包住原有 inner pool 生命周期代码（其中原来对 `temp` 的操作保持等价语义：原代码 `temp` 分配 +1 并 `autorelease` 进内层池，糖版 `autorelease(temp)` 交给当前内层池，`POOL_DRAIN` 释放之，`inner` 变量不再手动 `send(inner, sel("drain"))`；外层 `inner` 的 C 变量名若不需要可去掉以保持 `-Werror` 无未使用变量）。
  - 对象/值方法：`send(x, sel("retain"))`→`retain(x)`、`release`→`release(x)`（去掉 `send` 返回值忽略写法，直接语句）、`autorelease`→`autorelease(x)`、`retainCount` 的 `unbox_ullong(send(x, sel("retainCount")))`→`retain_count(x)`、`copy`→`copy(x)`、`description`→`description(x)`、`hash` 比较→`hash(a) == hash(b)`、`isEqual:` 布尔→`equal(a, b)`、`isKindOf:`→`is_kind_of(x, c)`、`isMemberOf:`→`is_member_of(x, c)`。
  - 构造：`send(cls, sel("new"))`→`OBJECT_NEW(cls)`（或 `OBJECT_ALLOC`+`OBJECT_INIT` 在合适处展示一次）；`null_object()`→`null()`（也可两处对照展示并注释等价）。
  - String/容器：`length` 的 `unbox_ullong(send(s, sel("length")))`→`STRING_LENGTH(s)`（配合 `%llu` 强转 `(unsigned long long)STRING_LENGTH(s)` 保持 printf 输出格式不变）、`appendString:`→`STRING_APPEND_STRING(s, other)`（注意原 `append_cstr` 若改糖则内部用临时 `+1` String 后 `release` 平衡）；`addObject:`→`ARRAY_ADD_OBJECT`，`count`→`(unsigned long long)ARRAY_COUNT(a)`，`containsObject:` 的 `unbox_bool`→`ARRAY_CONTAINS_OBJECT`；字典 `setObject:forKey:`→`DICT_SET_OBJECT_FOR_KEY(d, value, key)`（**先 value 后 key**）、`objectForKey:`→`DICT_OBJECT_FOR_KEY(d, key)`、`allKeys` 的 `count`→`(unsigned long long)ARRAY_COUNT(all_keys)`。
  - 保留原生并可在注释点明：建类 API、`sendSuper`、`class_getName`/`class_getSuperclass`/`class_getMetaclass`/`object_getClass`、`class_isFinalized`、`class_getInstanceSize`、`property_get*`、`send(alice, sel("name"))` 等属性 getter/setter、`box_*`/`unbox_*`、`string_from_cstr`/`string_cstr`、`send(x, sel("speak"/"greet"/"species"))` 自定义选择器。
- 绝不在释放后使用指针（如原代码先打印 `age` 的 `retainCount` 再 `release(age)`，顺序保持原样）。
- 运行 `python scripts/quality.py format examples/person_core_demo.c examples/person_sugar_demo.c`。

- [ ] **Step 3: 构建、CTest 与归一化 stdout 逐字节等价验证**

Run:
```powershell
cmake --build build
ctest --test-dir build --output-on-failure
python -c "import re, subprocess; a = subprocess.run(['./build/oop_demo_core.exe'], capture_output=True, text=True, check=True).stdout; b = subprocess.run(['./build/oop_demo_sugar.exe'], capture_output=True, text=True, check=True).stdout; n = lambda s: re.sub(r'0x[0-9a-fA-F]+', '0xADDR', s); assert n(a) == n(b), 'stdout mismatch'; print('demo stdout equivalent after address normalization:', len(a.splitlines()), 'lines')"
python scripts/quality.py lint examples/person_core_demo.c examples/person_sugar_demo.c
python scripts/check_contracts.py
```
Expected: 构建零警告；`ctest` 4/4 通过；Python 断言通过打印 `demo stdout equivalent after address normalization: ... lines`；clang-tidy 两个示例 0 告警；契约检查 OK。

- [ ] **Step 4: Commit**

```powershell
git add -A examples CMakeLists.txt
git commit -m "feat: add mirror pure-core and sugar example pair"
```

---

### Task 2: 新增 `Sugar comparison` 成对基准组（`bench/bench_sugar.c`）

**Files:**
- Modify: `bench/bench_harness.h`
- Modify: `bench/bench_harness.c`
- Modify: `bench/bench_main.c`
- Create: `bench/bench_sugar.c`

**Interfaces:**
- Consumes: `OopBenchFn` `void (*)(uint64_t iterations, uint64_t *sink)`、`OopBenchVerifyFn` `int (*)(void)`、`oop_bench_add(OopBenchGroup group, const char *name, uint64_t ops_per_iteration, OopBenchFn fn, OopBenchVerifyFn verify)`、公开 `<oop/oop.h>` 与 `<oop_sugar/oop_sugar.h>`。
- Produces: `OOP_BENCH_GROUP_SUGAR`（枚举追加在 `OOP_BENCH_GROUP_COMPOSITE` 之后，值为 4）、`void oop_bench_register_sugar(void)`；注册 8 个用例（组标题 `"Sugar comparison"`），`ops_per_iteration` 均为 1，全部 `verify != NULL`。

- [ ] **Step 1: 接分组枚举/harness/main 并验证链接 RED（缺实现）**

- `bench/bench_harness.h`：`OopBenchGroup` 中在 `OOP_BENCH_GROUP_COMPOSITE` 后追加 `OOP_BENCH_GROUP_SUGAR`；声明 `void oop_bench_register_sugar(void);`（紧跟 `oop_bench_register_composite` 声明之后）。
- `bench/bench_harness.c`：`group_title` 的 `switch` 在 `OOP_BENCH_GROUP_COMPOSITE` case 后加 `case OOP_BENCH_GROUP_SUGAR: return "Sugar comparison";`，原有 4 个 case 文本一字不改。
- `bench/bench_main.c`：在 `oop_bench_register_composite();` 后调用 `oop_bench_register_sugar();`。
- 此时还没有 `bench_sugar.c`（或函数未定义），运行：
  Run: `cmake --build build --target oop_bench`
  Expected: 链接失败，报 `undefined reference to oop_bench_register_sugar`（或 `oop_bench_register_sugar` 未定义引用）（RED）。

- [ ] **Step 2: 实现 `bench/bench_sugar.c`（4 对共 8 个用例 + 8 个 `verify`）转绿**

- 文件包含 `"bench_harness.h"`、`<oop/oop.h>`、`<oop_sugar/oop_sugar.h>`、`<stdint.h>`；仅用 `static` 函数（除 `oop_bench_register_sugar`）。遵循现有 `bench_utility.c` 的静态 fixture 模式：文件顶部小 fixture（如 64 个 `Number` 元素数组 `g_arr`、预装箱索引 `g_indices[64]`、查找探针 `g_probe`、一个可 retain 的基准对象 `g_obj`）在 `ensure_fixture()` 中创建一次并保留到进程结束（与原 `g_fx` 基准 fixture 生命周期惯例一致）；`verify` 函数在独立局部 pool 内检查逻辑并释放临时对象。
- 4 对用例（`ops_per_iteration` 全 1，`name` 与 `verify` 一一对应，且同一对共享相同 pool 策略）：
  1. `"retain+release raw (send)"` / `"retain+release sugar (macro)"`：
     - 函数内 `uint64_t acc = 0;` 对 `g_obj` 每次循环执行一次 retain 与一次 release（raw 用 `send(g_obj, sel("retain"))` / `send(g_obj, sel("release"))`；sugar 用 `retain(g_obj)` / `release(g_obj)`），把 `retain` 返回值或固定地址折算进 `acc`（例如 `acc += (uintptr_t)retain(...) != 0u;`），结束 `*sink += acc;`。无需 pool（retain/release 不 autorelease）。
     - `verify`：对临时 `box_int(1)`（+1）执行对应 retain/release 序列后 `retain_count` 或裸 `retainCount` 检查回到原值再 `release` 干净。
  2. `"array count raw (send + unbox)"` / `"array count sugar (ARRAY_COUNT)"`：
     - 循环内用局部 `id pool`（循环前 `make_pool()`）计时读取 `count`：raw 为 `unbox_ullong(send(g_arr, sel("count")))`，sugar 为 `(unsigned long long)ARRAY_COUNT(g_arr)`，累加进 `acc`；两边每 64 次迭代执行完全相同的一段 pool 维护（`if ((i & 63u) == 63u) { send(pool, sel("drain")); pool = make_pool(); }`）并在循环末尾 `send(pool, sel("drain")); *sink += acc;`。
  3. `"array contains raw (send + unbox)"` / `"array contains sugar (ARRAY_CONTAINS_OBJECT)"`：
     - 同上一对相同 pool 节奏与 `acc` 模式；raw 为 `unbox_bool(send(g_arr, sel("containsObject:"), g_probe))`（`g_probe` 选一个数组中存在的元素确保返回 true 而非全 false 常量），sugar 为 `ARRAY_CONTAINS_OBJECT(g_arr, g_probe)`，结果以 `1u/2u` 或 `1u` 折算进 `acc`。
  4. `"array objectAtIndex preboxed (raw send)"` / `"array objectAtIndex native size_t (sugar)"`：
     - 无 pool 循环（`objectAtIndex:` 返回借用元素不 autorelease）：raw 用 `send(g_arr, sel("objectAtIndex:"), g_indices[idx])`（预装箱索引），sugar 用 `ARRAY_OBJECT_AT_INDEX(g_arr, (size_t)idx)`（原生 `size_t` 下标，糖内部装箱并立即释放）；两边用完全相同的 `idx` 递增回绕逻辑与 `acc += unbox_ullong(elem);` 观测累加。函数名里的对比含义写进英文注释。
- **所有 8 个 `verify` 函数都各自创建并在返回前 `drain` 一个局部 pool**（只要验证里用到 `retainCount` 等 autoreleasing 选择器也不会触发无 pool abort；若调用了基准对象的全局 fixture 属性检查则用独立局部对象避免污染全局计数）；每个 `verify` 用局部 pool + 独立临时小容器（`OBJECT_NEW(Array)` 或 `send(Array, sel("new"))`）验证：对应宏/手写结果与预期值一致（count、contains、index 取值数值、retain/release 后 refcount 恢复），用完释放临时容器并 drain pool，返回 `int` 0/1。`oop_bench_register_sugar` 在 `OOP_BENCH_GROUP_SUGAR` 下按上面 1→4 raw 紧接 sugar 的顺序调用 8 次 `oop_bench_add(..., 1, fn, verify)`。

- [ ] **Step 3: 格式化、构建、运行 Debug `oop_bench` 验证自检 0 失败与机器协议组名**

- `git add -N bench/bench_sugar.c` 后跑 `python scripts/quality.py format bench/bench_harness.h bench/bench_harness.c bench/bench_main.c bench/bench_sugar.c` 与 `python scripts/quality.py lint bench/bench_harness.c bench/bench_main.c bench/bench_sugar.c`。
- Run:
  - `cmake --build build`（零警告）
  - `./build/oop_bench.exe`（普通模式运行，记录耗时；输出落临时文件读取末尾与 `Sugar comparison` 段）
  - `./build/oop_bench.exe --machine` 同样验证退出码 0（可分开跑或复用一次普通一次机器）
- Expected: 普通输出含 `== Sugar comparison ==` 与 8 个新用例名称行，末尾 `Summary: 42 benchmarks, 42 passed, 0 failed in ...`；`--machine` 输出含 `OOP_BENCH_GROUP	Sugar comparison` 且最后 `OOP_BENCH_SUMMARY` 字段 `passed == total == 42`、`failed == 0`。旧 4 组组标题字符串保持原样。
- 额外跑 `python scripts/check_contracts.py` 确认 bench 新文件头包含规则通过。

- [ ] **Step 4: Commit**

```powershell
git add bench/bench_harness.h bench/bench_harness.c bench/bench_main.c bench/bench_sugar.c
git commit -m "feat: add paired sugar comparison benchmark group"
```

---

### Task 3: 文档、脚本帮助文本与主设计文档同步 + 全量门禁 + Release 基准实测

**Files:**
- Modify: `scripts/quality.py`
- Modify: `README.md`
- Modify: `README_zh.md`
- Modify: `AGENTS.md`
- Modify: `docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md`

**Interfaces:**
- Consumes: Task 1 的 `examples/person_core_demo.c`、`examples/person_sugar_demo.c` 与目标 `oop_demo_core`/`oop_demo_sugar`；Task 2 的 `"Sugar comparison"` 组。
- Produces: 所有现行文档和脚本帮助文本与新目标名、4 个 CTest 测试、新基准组保持一致；全量门禁与 Release 基准验证通过。

- [ ] **Step 1: 全量找出旧引用位置（精确清单驱动修改）**

Run: `python -c "from pathlib import Path; import re; pats = re.compile(r'person_demo\.c|oop_demo\b'); files = ['CMakeLists.txt', 'AGENTS.md', 'README.md', 'README_zh.md', 'scripts/quality.py', 'docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md']; [print(f'{p}:{i}: {l.strip()}') for p in files for i, l in enumerate(Path(p).read_text(encoding='utf-8').splitlines(), 1) if pats.search(l)]"`
Expected: 打印所有待改行的精确文本（`CMakeLists.txt` 应为 0 命中，其余文件按命中逐处更新；历史计划文件不在列表中不改）。

- [ ] **Step 2: 更新全部文档与 `quality.py` 帮助文本**

- `scripts/quality.py`：`test` 帮助行改为 `"  test           Configure, build and run ctest (all registered tests)\n"`。
- `README.md` 与 `README_zh.md`（两份对应更新，中文写中文、英文写英文）：
  - Quick start 代码块中 `./build/oop_demo.exe` 改为同时运行 `./build/oop_demo_core.exe` 与 `./build/oop_demo_sugar.exe`（附 POSIX 无 `.exe` 注释），其后的 `oop_demo` 介绍段落改为介绍两份逐节镜像示例（纯核心 vs 糖版，输出行为一致，仅写法不同），并给出对比命令 `git diff --no-index examples/person_core_demo.c examples/person_sugar_demo.c`（Windows PowerShell 同样适用 git）。
  - 第 139 行附近链接 `examples/person_demo.c` 改为同时链接 `examples/person_core_demo.c`（纯核心版）与 `examples/person_sugar_demo.c`（糖版）。
  - pre-push 钩子说明（第 63 行附近）括号内的测试列表更新为 `oop_tests`、`oop_sugar_tests`、`oop_demo_core`、`oop_demo_sugar`（4 个 CTest 测试）。
  - Benchmarks 小节：分组列表在 Composite scenarios 后加一条 **Sugar comparison**（组名写 `Sugar comparison`），解释它包含 4 对相邻的 raw-vs-sugar 微基准，其中 `retain+release` 和标量 `count`/`contains` 对用来验证糖展开开销等价于手写，最后一对原生 `size_t` 下标糖对比预装箱索引 raw 查找，专门量化糖内部临时装箱/释放索引的便利成本（说明这一对的 ns/op 差异来自装箱分配而非派发变慢）；仍注明 `oop_bench` 不注册进 CTest。
  - 仓库结构表：原 `examples/person_demo.c` 行拆为 `examples/person_core_demo.c` 与 `examples/person_sugar_demo.c` 两行；在 `bench/` 行补充或单独一行列出 `bench/bench_sugar.c`（糖对照基准模块）；`CMakeLists.txt` 行的目标列表加 `oop_demo_core`、`oop_demo_sugar`（去掉 `oop_demo`）。
  - 若 README 语法糖章节里有引用旧 demo 目标名（grep 结果确认）一并修正。
- `AGENTS.md`：
  - `Example:` 行改为 `examples/person_core_demo.c`（pure core）与 `examples/person_sugar_demo.c`（sugar mirror）。
  - Build and Test 代码块 `./build/oop_demo.exe` 行改为 `oop_demo_core` 和 `oop_demo_sugar` 两个命令（带 POSIX 注释）。
  - `file(GLOB ...)` 段更新：demo 改为固定两个目标 `oop_demo_core`（源 `examples/person_core_demo.c`）和 `oop_demo_sugar`（源 `examples/person_sugar_demo.c`），`ctest` 运行 `oop_tests`、`oop_sugar_tests`、`oop_demo_core`、`oop_demo_sugar` 四个测试。把下文提到 `oop_demo` 手动运行的句子同步为 `oop_demo_core`/`oop_demo_sugar`。
  - Test Conventions 里 `examples/person_demo.c` 的包含规则改为：`examples/person_core_demo.c` 只用 `<oop/oop.h>`，`examples/person_sugar_demo.c` 用 `<oop_sugar/oop_sugar.h>`（与 `<oop/oop.h>`）；两者均只用公开头、不调用内部 `oop_*` 助手、不含 `<oop/oop_*.h>`。补一句两示例镜像应保持 stdout（地址归一化后）一致。
  - 新增/补充一句 Benchmark 规则（可放在 Code Style 或 Build 段附近）：核心 `bench/bench_{core,runtime,utility,composite}.c` 保持只用 `<oop/oop.h>` 作为核心基线；糖的成对对照基准只放在 `bench/bench_sugar.c`（组 `OOP_BENCH_GROUP_SUGAR`），新基准用例必须提供非空 `verify` 回调。
- 主设计文档 `docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md`：先用 `read` 工具读取第 745–790 行拿到精确中文原文，再用 `edit` 工具把涉及 `examples/person_demo.c`、`oop_demo`、示例仅包含 `<oop/oop.h>` 的现行规范句子更新为两个示例文件、`oop_demo_core`/`oop_demo_sugar` 两目标（以及测试计数/第 4 条验收句对应描述）。严禁在 PowerShell 内联双引号里写带反引号的中文 Python 字符串（上次已踩过转义坑），统一用 `read`/`edit` 工具处理 UTF-8 中文文件。

- [ ] **Step 3: 旧引用零残留 grep 与 Python 自测**

Run:
```powershell
python -c "from pathlib import Path; import re; pats = re.compile(r'person_demo\.c|(?<![a-z_])oop_demo(?![a-z_])'); files = ['CMakeLists.txt', 'AGENTS.md', 'README.md', 'README_zh.md', 'scripts/quality.py', 'docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md']; hits = [f'{p}:{i}: {l}' for p in files for i, l in enumerate(Path(p).read_text(encoding='utf-8').splitlines(), 1) if pats.search(l)]; print('\n'.join(hits)); assert not hits, 'stale references remain'"
python scripts/test_check_contracts.py
python scripts/test_quality.py
```
Expected: Python 无断言失败（hits 为空，注意不要把 `oop_demo_core` 误判为 `oop_demo`——正则已用负向断言排除 `_` 后缀），两个 Python 自测 OK。

- [ ] **Step 4: 全量 pre-push 与 Doxygen 门禁**

新文件在 Task 2 已 `git add`（或 commit 过，均已被 `git ls-files` 收录），运行：
```powershell
python scripts/quality.py pre-push
python scripts/quality.py docs
```
Expected: `pre-push` 的 hygiene、contracts、format-check、全量 clang-tidy（应检查约 42 个 `.c` 文件，0 failed）和 Debug 构建 + CTest **4/4 通过**；`docs` 退出码 0 无 warning。

- [ ] **Step 5: Release 全量基准实测并记录 Sugar comparison 数据**

Run:
```powershell
cmake -S . -B build-release -G Ninja -DCMAKE_C_COMPILER="C:\Users\24238\scoop\apps\mingw\current\bin\gcc.exe" -DCMAKE_BUILD_TYPE=Release
cmake --build build-release
./build-release/oop_bench.exe | Out-File -FilePath "$env:TEMP\oop_bench_release.log" -Encoding utf8
Get-Content "$env:TEMP\oop_bench_release.log" | Select-Object -Last 20
```
（或读取完整输出中的 `== Sugar comparison ==` 段至 `Summary:` 行。）
Expected: `Summary: 42 benchmarks, 42 passed, 0 failed in ...`，退出码 0。把 Sugar comparison 段 8 行的实测 ns/op 数字留在工具输出里，供最终汇报引用（同时确认旧 4 组标题与 34 个旧用例名照旧输出）。确认 `build-release/` 未被 git 跟踪（检查 `git status --short`，若 `.gitignore` 只忽略 `build/` 导致 `build-release/` 显示未跟踪，则删除临时 `build-release/` 目录或确认忽略规则——**优先运行前检查 `.gitignore`**，若 `build*` 未覆盖 `build-release` 就在跑完后删除 `build-release/` 或改用仓库内忽略路径，保持工作区干净，不修改 `.gitignore` 除非必要）。记录说明：`README.md` 自身建议用 `build-release`，检查 `.gitignore` 是否已含 `build*/` 或 `build-release/`；若未包含，跑完后把 Release 可执行文件与中间文件删除（`Remove-Item -Recurse -Force build-release`）并注明实测已完成，避免留下未跟踪构建产物。

- [ ] **Step 6: Commit 文档收尾**

```powershell
git add scripts/quality.py README.md README_zh.md AGENTS.md docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md
git commit -m "docs: update demo and benchmark references for core and sugar versions"
```

---

### 收尾（Task 3 之后，由执行者在本会话完成）

1. 整分支（相对 `main` = `8130f7f`，`git diff 8130f7f..HEAD`）做一次独立 reviewer 复审或按 executing-plans 规范派 fresh reviewer；Critical/Important 按 TDD 修复后重跑全门禁。
2. 清理本计划 SDD 台账目录（保留 Ruling 与 minor 信息到最终汇报上下文）。
3. 按用户已明确给出的授权执行 `finishing-a-development-branch` **Option 1（本地合并回 `main`，不推远端）**：
   - 确认是普通仓库（非独立 worktree）、工作区干净，`main` 仍指向 `8130f7f`（无外部新提交）；
   - `git switch main`，`git merge feat/demo-pair-and-sugar-bench`（应 fast-forward）；
   - 在合并后的 `main` 上 `cmake --build build` 并运行 `ctest --test-dir build --output-on-failure`（4/4 通过）；
   - 全绿后 `git branch -d feat/demo-pair-and-sugar-bench`；
   - 确认 `git status` 干净、`V1.0` tag 仍指向 `e7615c8`、未向远端推送。
