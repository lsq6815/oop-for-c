# 成对示例（纯核心 / 糖）与糖对照基准设计文档

日期：2027-01-02
基线：`main`（`8130f7f`，已包含 `<oop_sugar/oop_sugar.h>` 糖层）

## 1. 目标

1. 提供两份结构严格镜像的示例文件：纯核心版与糖版，方便用户并排阅读或直接 diff，看清糖到底省了哪些字、哪些地方仍写原生 `send`/runtime API。
2. Benchmark 保持核心运行时基线纯净，同时新增一组“纯 `send` 写法 vs 糖写法”成对基准，用数据回答：纯透传糖是否零运行时开销、标量拆箱糖是否与手写拆箱等价、原生 `size_t` 下标糖的装箱便利要付出多少 ns/op 成本。

## 2. 非目标与硬约束

- 不修改核心 runtime（`src/core/`、`src/stdlib/`、`src/oop_internal.h`、`include/oop/`）或糖头 `<oop_sugar/oop_sugar.h>` 的实现。
- 不改动现有 4 个基准模块（`bench_core.c`、`bench_runtime.c`、`bench_utility.c`、`bench_composite.c`）的任何计时或验证代码——它们继续只用 `<oop/oop.h>`，作为核心基线。
- 示例和基准遵守既有契约：纯 C11、`-Wall -Wextra -Wpedantic -Werror`、禁平台宏/扩展/可变参数宏；`examples/` 不使用引号本地头；`bench/` 只用 `"bench_harness.h"`；MRC `+1` 全部显式释放或 autorelease 平衡（不依赖进程退出回收非 abort 测试的临时对象）。

## 3. Approaches

### 示例组织（已选：对称命名镜像方案 B）

- 保留原文件内容作为纯核心基线，改名为 `examples/person_core_demo.c`（`git mv` 保留历史）；新增 `examples/person_sugar_demo.c`。
- 未选 `person_demo.c` + `person_sugar_demo.c` 非对称保留命名（用户明确选择对称命名 B）。

### 基准组织（已选：核心基准不动 + 追加成对对照组 A+B）

- 未选把原 `bench_*.c` 改写成糖：因为原基准刻意在计时区外预装箱索引（如 `bench_array_object_at_index` 传 `g_fx.big_indices[idx]`），糖的原生下标宏会把 `box_ullong`/`release` 塞进计时区，测的不再是 `objectAtIndex:` 派发开销；且让核心基准随宏实现漂移会破坏基线可比性。
- 也不只把纯透传宏零散替换进原 fixture（收益小、风格混杂）。

## 4. 示例设计

- **文件与目标**：
  - `examples/person_core_demo.c`（纯核心，只包含 `<oop/oop.h>` 与 `<stdio.h>`）→ CMake 目标 `oop_demo_core`，CTest 名 `oop_demo_core`。
  - `examples/person_sugar_demo.c`（糖版，包含 `<oop/oop.h>` 与 `<oop_sugar/oop_sugar.h>`、`<stdio.h>`）→ CMake 目标 `oop_demo_sugar`，CTest 名 `oop_demo_sugar`。
  - 两个目标都用 `-Wall -Wextra -Wpedantic -Werror`。移除 CMake 里旧的 `if(EXISTS ... person_demo.c)` / `oop_demo` 块，替换为上述两个明确目标（不再保留名为 `oop_demo` 的重复可执行程序，避免第三个冗余目标让人分不清哪个是核心版）。
  - `ctest` 因此运行 4 个测试：`oop_tests`、`oop_sugar_tests`、`oop_demo_core`、`oop_demo_sugar`。
- **镜像原则**：
  - 两个文件保持相同的 9 个 `print_section` 章节标题、相同的 `build_animal` / `build_person` 类与属性定义、相同的 IMP 与 `dealloc` 打印文本（`[dealloc] Person ...`）、相同的演示执行顺序和 printf 格式串。
  - 糖版优先在对应位置替换为糖：MRC 用 `retain`/`release`/`autorelease`，拷贝与描述用 `copy`/`description`，哈希/相等/类型判断用 `hash`/`equal`/`is_kind_of`/`is_member_of`/`responds_to`，引用计数用 `retain_count`，分配构造用 `OBJECT_ALLOC`/`OBJECT_NEW`/`OBJECT_INIT`，容器操作用 `ARRAY_*` / `DICT_*`（注意 `DICT_SET_OBJECT_FOR_KEY(d, value, key)` 先 value 后 key）/`STRING_APPEND_STRING`/`STRING_LENGTH`/`STRING_BYTE_AT`，`Null` 用 `null()`；外层池用 `POOL_NEW;` … `POOL_DRAIN;`，第 8 节内层池放在独立 `{ ... }` 块内用嵌套 `POOL_NEW;` … `POOL_DRAIN;`（严格配对，不提前 `return`/`goto`）。
  - **故意保留原生写法的地方**（并在注释里简短点明“糖不包这里”）：`class_create`/`class_addProperty`/`class_addMethod`/`class_finalize` 等建类原语，`sendSuper`，`class_getName`/`class_getSuperclass`/`class_getMetaclass`/`object_getClass` 等查询函数，`send(obj, sel("name"))` 等属性 getter（及 `setName:` 等 setter），`box_*`/`unbox_*`/`box`/`unbox_as`，`string_from_cstr`/`string_cstr`，以及运行时任意自定义选择器（`speak`、`greet`、`species`、`appendString:` 若用大写 `STRING_APPEND_STRING` 则在对应容器/String 处展示）的发送。
  - 糖版文件头注释给出对比命令：`git diff --no-index examples/person_core_demo.c examples/person_sugar_demo.c`（PowerShell 下也可用 `Compare-Object`）。
- **行为等价验证**：两个 demo 的程序 stdout 在将 `0x[0-9a-fA-F]+` 归一化为 `<ADDR>` 后**逐字节完全一致**（保证 `[dealloc]` 顺序、计数文本、容器描述文本全部相同）。实现后用 Python 脚本同时运行两个可执行文件比对归一化输出；CTest 同时把两者作为退出码测试跑通。

## 5. 糖对照基准设计（`bench/bench_sugar.c`）

- **分组接线**：在 `bench/bench_harness.h` 的 `OopBenchGroup` 末尾追加 `OOP_BENCH_GROUP_SUGAR`（不改动现有 0–3 枚举值），声明 `void oop_bench_register_sugar(void);`；在 `bench/bench_harness.c` 的 `group_title` 中为该枚举返回 `"Sugar comparison"`；在 `bench/bench_main.c` 末尾调用 `oop_bench_register_sugar();`（排在最后，不改变前 4 组输出顺序）。`bench/bench_sugar.c` 由既有 `bench/*.c` glob 自动编入 `oop_bench`。
- **Harness 兼容**：harness 对每条用例先执行 `verify` 回调（返回 0 记失败并跳过计时，最终退出码非 0），机器可读协议动态输出组名字符串；`scripts/run.sh` 与 `scripts/run.ps1` 按协议透传组名，**无需修改 runner**。
- **8 个用例（4 对，按 raw → sugar 相邻注册，使同对在两行紧挨显示）**：所有循环都把观测值累加进 `*sink` 防止优化；第 1、4 对两边都不用 pool，第 2、3 对两边 pool 管理与 `drain` 节奏完全相同（只让目标操作不同），`ops_per_iteration` 均为 1，全部配有非 NULL 的 `verify` 正确性检查（下表用例名为最终实现注册的精确名称）：

  | 对 | 用例名（raw / sugar） | 计时区内的操作 | 考察点 |
  |---|---|---|---|
  | 1 | `retain+release (raw send)` / `retain+release (sugar macros)` | 对非 nil 对象每次 1 次 retain + 1 次 release（两边均无 pool） | `retain`/`release` 宏展开是否等价于直接 `send`（预期 ns/op 接近） |
  | 2 | `array count (raw unbox)` / `array count (sugar ARRAY_COUNT)` | 1 次 `count` + 拆箱为 C 整数；每 64 次迭代两边同样 drain 重建 pool | 标量糖与手写 `unbox_ullong(send(...))` 是否等价 |
  | 3 | `array contains (raw unbox)` / `array contains (sugar macro)` | 1 次 `containsObject:` + `unbox_bool`；每 64 次迭代同样 drain 重建 pool | 谓词糖 `bool` 与手写 `unbox_bool` 是否等价 |
  | 4 | `objectAtIndex preboxed (raw send)` / `objectAtIndex native size_t (sugar)` | 1 次 `objectAtIndex:` 取值并 `unbox_ullong`；raw 用预装箱 `Number` 索引（无每步分配，无 pool），sugar 用原生 `size_t` 下标 `ARRAY_OBJECT_AT_INDEX`（每次内部 `box_ullong` + `release`） | 量化“原生下标便利”相对预装箱索引的分配/释放成本（刻意展示差异，名称与 README 解释清楚原因） |

- 用例总数由现有 34 增至 42（低于 harness 的 `OOP_BENCH_MAX_CASES = 128` 上限）。
- `bench_sugar.c` 的索引循环与计时内不重复求值；计时用例里临时装箱索引由糖头内部 `release` 干净处理（已由其测试覆盖）。
- 验证时除 Debug 下构建运行外，额外用 Release 构建（`build-release`）运行一次 `oop_bench`，确认 `Summary: 42 benchmarks, 42 passed, 0 failed` 并记录 Sugar comparison 组的实测对比数字供用户参考（性能数字不在 CI/测试里做强阈值断言，避免机器噪声导致 flaky）。

## 6. 文档与脚本引用同步

- `scripts/quality.py`：帮助文本 `test` 一行改为 `Configure, build and run ctest (all registered tests)`（不再硬编码可执行目标清单，后续加目标不易过期）。
- `README.md` 与 `README_zh.md`：
  - Quick start 改为构建后运行 `./build/oop_demo_core.exe` 与 `./build/oop_demo_sugar.exe`（POSIX 去掉 `.exe`），介绍两份镜像示例及并排 diff 命令；pre-push 说明处提到的新测试集合同步为四个 CTest 测试（`oop_tests`、`oop_sugar_tests`、`oop_demo_core`、`oop_demo_sugar`）。
  - 仓库结构表更新示例文件行、`bench/bench_sugar.c` 与 `CMakeLists.txt` 目标列表。
  - Benchmarks 小节分组列表新增 **Sugar comparison**（英文组标题 `"Sugar comparison"`），并说明第 4 对原生下标宏会在计时内含装箱/释放，故与预装箱索引 raw 查找对比时数值更高属于预期测量内容；所有基准仍不注册进 CTest。
- `AGENTS.md`：
  - Authoritative Documents 的 `Example` 行改为 `examples/person_core_demo.c` 与 `examples/person_sugar_demo.c`。
  - Build and Test 代码块示例命令更新、demo 目标/CTest 说明更新（`oop_demo_core`、`oop_demo_sugar` 与 4 个 CTest 测试）。
  - Test Conventions 公共头规则更新：纯核心示例只用 `<oop/oop.h>`；糖示例允许 `<oop_sugar/oop_sugar.h>`（两者均不得包含 `<oop/oop_*.h>` 子头或内部头）。Benchmark 段补充核心基准保持纯 `<oop/oop.h>`、糖对照集中在 `bench_sugar.c`。
- 主设计文档 `docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md`：用 `edit`/`read`（UTF-8 安全）把涉及 `examples/person_demo.c` 与 `oop_demo` 的现行规范句子更新为两份示例与新目标名。历史计划文档 `docs/superpowers/plans/2026-12-31-oop-c-runtime.md` 作为历史记录不改。
- 检查并确认 `.github/workflows/*.yml` 与 `scripts/run.ps1` / `run.sh` 无残留对 `oop_demo` 单目标或 `person_demo.c` 的硬编码引用（CI 用 `cmake --build build` 全量构建和 `ctest` 自动适配）。

## 7. 实施与验收顺序

1. 在特性分支 `feat/demo-pair-and-sugar-bench` 上按 TDD/门禁推进：
   - 先改 CMake 注册 `oop_demo_core` / `oop_demo_sugar`（`git mv` 核心示例后缺糖版文件时配置/构建失败即 RED），写 `person_sugar_demo.c` 转绿，并用 Python 验证两份 stdout（地址归一化后）一致。
   - 再接 `OOP_BENCH_GROUP_SUGAR` 与 `bench_main.c` 调用（`bench_sugar.c` 未实现时链接失败即 RED），实现 `bench_sugar.c` 后构建并运行 `oop_bench` 自检全过。
   - 同步全部文档与 `quality.py` 帮助文本，提交各阶段独立 commit。
2. 完整门禁：
   - `python scripts/test_check_contracts.py`、`python scripts/test_quality.py` 通过；
   - `python scripts/quality.py pre-push` 全过（含 `bench_sugar.c` 与两个示例的 clang-tidy 零告警、CTest 4/4 通过；新文件需先 `git add` 使其进入 `git ls-files`）；
   - `python scripts/quality.py docs`（`WARN_AS_ERROR = YES`）通过；
   - Debug `oop_bench` 或 Release `oop_bench` 运行 `0 failed`（Release 全量运行记录对照数据）。
3. 合并与收尾：经用户确认后本地合并回 `main`（不推远端），跑合并后完整 `ctest`，删除已合并的特性分支；`V1.0` tag 保持不动。
