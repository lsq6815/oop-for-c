# OOP-for-C 代码工程化 Harness 设计文档

- 日期：2027-01-01
- 状态：已批准（用户选定路线 B、LLVM 工具来源与 hook 分配，并补充将 `_cmd` 改名为 `cmd`）
- 范围：仓库工程化检查链（format / lint / 契约检查 / Git hooks / CMake targets / CI），不改运行时语义

## 1. 意图与目标

把 `AGENTS.md` 中靠人工遵守的工程红线（纯 C11、无 GNU 扩展与平台 API、公开头边界、测试模块注册、CMake 编译约束）和 C 代码质量（统一格式、`clang-tidy` 深度静态分析）变成可本地自动执行、可推送前全量兜底、可在 CI 复现的机器门禁。

### 目标
- 统一 C 格式化（`clang-format`）与静态分析（`clang-tidy`，开启 `clang-analyzer` / `bugprone` / `cert` / `portability` / `performance` 族并剔除明确误报项）。
- 项目专用契约 linter（纯 Python 标准库）覆盖通用 linter 不懂的仓库约束。
- Git hooks：每次提交跑快项（< 5 秒），每次推送跑全量质量检查与 `build + ctest`（含 `oop_demo`）。
- CMake 自定义质量 targets 与 GitHub Actions CI；README（中英文）与 `AGENTS.md` 同步新命令。
- IMP 形参名由 `_cmd` 改为 `cmd`（致敬 Objective-C 的历史命名，非 ABI/类型约束），保留保留标识符检查开启。

### 非目标与反目标
- 不改运行时语义、公开函数签名类型或对象布局；C 库本身不依赖 Python 或任何第三方库。
- 不在 MinGW 上引入不稳定的 AddressSanitizer 门禁；不引入 cppcheck 或 `-fanalyzer` 作为额外门禁。
- hook 不在提交时静默改写用户文件（format 与 hook 分离，失败时提示运行 format 命令）。

## 2. 已验证的环境事实（2027-01-01 实测）
- 本机 Scoop 安装 `mingw-mstorsjo-llvm-ucrt`（LLVM 23.1.8，MinGW UCRT 原生 `clang-format.exe` / `clang-tidy.exe`）。MinGW 版 clang-tidy 默认目标与 GCC 兼容，传 `-std=c11 -Iinclude -Isrc` 即可直接分析，无系统头错误。
- OpenCode 已运行会话的子进程可能继承旧 `PATH`；质量脚本在 Windows 找不到二进制时自动从注册表重读 `Machine` + `User` 的 `Path` 合并重试。
- 已安装 `pre-commit 4.6.0`、Python 3.14、GitHub 远端 `git@github.com:lsq6815/oop-for-c.git`。
- `.clang-tidy` 候选规则实测：全仓 38 个 `.c` 文件 0 错误；当时除 `_cmd` 保留标识符告警（现已通过改名为 `cmd` 全部消除）外仅 6 处遗留告警（详见 4.4）。

## 3. Approaches（考虑过的方案）

| 决策点 | 方案 | 取舍与结论 |
|---|---|---|
| 静态分析工具 | A: cppcheck + 契约 lint；B: clang-tidy 深度分析；C: 仅用 GCC `-fanalyzer` | **选 B**。cppcheck 深度较弱；`-fanalyzer` 对 weak 槽类型双关有设计内误报。clang-tidy 实测基线干净（仅 6 处待处理项） |
| LLVM 版本来源 | A: pre-commit mirror 锁定下载；B: 本机 Scoop LLVM + 环境变量覆盖 | **选 B**。用户已通过 Scoop 安装 LLVM 23.1.8；脚本默认查 `PATH`，支持 `CLANG_FORMAT`/`CLANG_TIDY` 环境变量覆盖，并处理 Windows 旧 shell 的 PATH 刷新 |
| Git hook 框架 | A: pre-commit 框架（全 local hook）；B: 原生 `.githooks` + `core.hooksPath` | **选 A**。本机已装 pre-commit；配置 `repo: local` + `language: python` 后零外部仓库克隆，local hook 不设额外依赖时离线建本地 venv，venv 内 `python` 在 Windows/POSIX 均存在 |
| 格式化基线 | 一次性全量格式化；只格式化改动行 | **一次性全量格式化**。候选规则贴近现状（4 空格、K&R、保留无 else 单行 if），实测约改 36/38 个文件、约 1000 行（~11%），之后统一严格 `--dry-run -Werror` |
| IMP 参数名 | 保留 `_cmd` 并关 3 条保留标识符检查；改为 `cmd` | **改为 `cmd`**（用户决定）。词边界替换不影响任何成员访问，改后保留 `bugprone-reserved-identifier` / `cert-dcl37-c` / `cert-dcl51-cpp` 全部开启 |

## 4. 工具链组件设计

### 4.1 `.clang-format`
LLVM 23 语法实测有效配置：
- `BasedOnStyle: LLVM`, `Language: Cpp`
- `IndentWidth: 4`, `ContinuationIndentWidth: 4`, `TabWidth: 4`, `UseTab: Never`, `ColumnLimit: 100`
- `BreakBeforeBraces: Attach`, `AllowShortIfStatementsOnASingleLine: WithoutElse`
- `AllowShortFunctionsOnASingleLine: {Empty: true, Inline: true, Other: false}`
- `AllowShortLoopsOnASingleLine: false`, `AllowShortBlocksOnASingleLine: Never`
- `AlignConsecutiveMacros: {Enabled: true}`, `KeepEmptyLinesAtTheStartOfBlocks: false`

### 4.2 `.clang-tidy`
- `Checks`：`clang-analyzer-*,bugprone-*,cert-*,portability-*,performance-*`，并关闭以下 5 项（附 YAML 注释说明）：
  - `bugprone-signed-bitwise`（大量以无符号标志位移位/混合符号运算的惯用写法告警过多）
  - `bugprone-easily-swappable-parameters`（IMP 统一签名 `id, Method, const id*, size_t` 相邻类型必然可交换）
  - `bugprone-multi-level-implicit-pointer-conversion`（设计明确允许 weak 槽在 `id`/`void*` 间转换）
  - `clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling`（推荐 Annex K `memcpy_s` 等函数在 MinGW C11 环境不可用）
  - `cert-err33-c`（日志/诊断用 `fprintf` 等返回值不强制消费）
- 保留开启：`bugprone-reserved-identifier`、`cert-dcl37-c`、`cert-dcl51-cpp`（由 `_cmd` → `cmd` 改名保证零告警）。
- `HeaderFilterRegex`：覆盖 `src|include|tests|bench|examples` 目录下的文件。
- `WarningsAsErrors: '*'`。调用端额外传 `-warnings-as-errors=*` 确保告警返回非零退出码。

### 4.3 `_cmd` → `cmd` 改名范围
- 代码：`include/oop/oop.h`、`src/*.c`、`src/oop_internal.h`、`tests/*.c`、`bench/*.c`、`examples/person_demo.c`。
- 文档：`AGENTS.md`、`README.md`、`README_zh.md`、`docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md`、`docs/superpowers/plans/2026-12-31-oop-c-runtime.md`。
- 统一按词边界 `\b_cmd\b` 替换为 `cmd`（已核实无 `->_cmd` / `._cmd` 成员名）。AGENTS.md 中关于 IMP 签名和 `argc` 选择器冒号数的表述同步更新为 `cmd`。

### 4.4 遗留 6 处告警清理原则
1. `bench/bench_composite.c`：`bugprone-implicit-widening-of-multiplication-result` → 指针偏移前先显式转换为 `size_t` 再相乘。
2. `bench/bench_harness.c`：2 处 `clang-analyzer-deadcode.DeadStores`（`a`、`c`）→ 先核实是否与基准统计/防优化汇聚有关，再做最小正确清理（不改基准测量语义，跑 `oop_bench` 验证）。
3. `src/runtime.c` `create_class_pair`：`bugprone-not-null-terminated-result` → 代码已 `strlen(s)+1` 分配并拷贝 `len` 字节、由调用方或拷贝本身保证结尾；若调整写法不能消除误报，加带理由的局部 `// NOLINT(bugprone-not-null-terminated-result)`。
4. `tests/test_abstract_values.c`：`performance-no-int-to-ptr` → 测试用非解引用伪指针值，加带理由的局部 `// NOLINT(performance-no-int-to-ptr)` 或等价安全构造。
5. `tests/test_harness.c`：`bugprone-command-processor,cert-env33-c` → 故意 `system()` 派生 abort 子进程，在该行加带理由的 `// NOLINT(bugprone-command-processor,cert-env33-c)`，保留对其他位置 `system()` 调用的拦截。

### 4.5 契约 linter：`scripts/check_contracts.py`（纯 Python 标准库）
先做 C 注释与字符串/字符字面量剥离（保留换行与字符位置，避免字符串里出现 `"windows.h"` 或注释示例触发误报），再执行：
- **头文件白名单**：仅允许 ISO C11 标准头（明确排除 `<threads.h>`、`<stdatomic.h>`；C23 专有头不在白名单）与 `<oop/oop.h>`。
  - 引号本地头：`src/` 允许 `src/` 下存在的 `"*.h"`（含 `oop_internal.h`）；`tests/` 仅 `"test_harness.h"`；`bench/` 仅 `"bench_harness.h"`；`examples/` 不允许本地头；禁止任何 `../` 相对路径越界。
- **禁扩展**：`\b(typeof|__typeof__?|__attribute__|__declspec|__int128|__asm__?|asm)\b`、`__builtin_` 前缀、`##\s*__VA_ARGS__`、`__VA_OPT__`。
- **禁平台条件宏**（仅 `src/` 与 `include/`）：`_WIN32`、`_WIN64`、`__linux__?`、`__unix__`、`__APPLE__`、`__MACH__`、`__CYGWIN__`、`__MINGW(32|64)__`。
- **测试模块注册完整性**：所有 `tests/test_*.c`（不含 `test_main.c`）中以 `{` 开头的 `void oop_register_<name>_tests(void)` 定义，必须在 `tests/test_main.c` 中有对应声明（`;` 结尾）并在 `register_all_tests` 中调用。
- **公开 IMP typedef 约定**：`include/oop/oop.h` 含 `typedef id (*IMP)(id self, Method cmd, const id *args, size_t argc);`。
- **CMake 不变量**：`CMakeLists.txt` 保留 `CMAKE_C_STANDARD 11`、`CMAKE_C_EXTENSIONS OFF`、`-Wall -Wextra -Wpedantic -Werror`，且不含 `-std=gnu`。
- CLI 接口：`python scripts/check_contracts.py [files...]`；不传文件时检查 `git ls-files` 下所有相关文件；无论传哪些文件，测试注册、IMP typedef 与 CMake 不变量始终全量检查（毫秒级）。退出码 0/1，诊断格式 `path:line: message`。

## 5. 统一入口、hooks、CMake 与 CI

### 5.1 `scripts/quality.py`（纯 Python 标准库）
- 所有子进程 `cwd` 固定为仓库根目录 `ROOT`；文件参数支持绝对或相对路径，内部归一化为相对 `ROOT` 的路径。
- 工具解析：优先环境变量 `CLANG_FORMAT` / `CLANG_TIDY`，其次 `shutil.which`；Windows 找不到时从注册表 `Machine` + `User` 重读 `Path` 合并重试；仍找不到则打印安装/重开终端提示并退出非零。
- 子命令：
  - `format [files...]` / `format-check [files...]`：对默认全部 git 跟踪的 `.c/.h`（或给定文件）运行 `clang-format -i` / `clang-format --dry-run -Werror`。
  - `lint [files...]`：对默认全部 git 跟踪的 `.c` 文件（或给定 `.c` 文件）用 `ThreadPoolExecutor`（`max_workers=min(8, os.cpu_count() or 4)`）并发跑 `clang-tidy <file> -warnings-as-errors='*' -- -std=c11 -Iinclude -Isrc -Itests -Ibench`，汇总失败文件与诊断。
  - `contracts [files...]`：调用 `check_contracts.main`。
  - `hygiene [files...]`：检查非 Markdown 文本行尾空白（`.md` 允许 Markdown 双空格换行）与文件末尾换行（不强制 LF/CRLF，尊重 `core.autocrlf`）。默认范围为 git 跟踪的文本扩展名（`.c/.h/.py/.cmake/.yml/.yaml/.txt` 与 `CMakeLists.txt`、`.md`）。
  - `test`：依次 `cmake -S ROOT -B ROOT/build -DCMAKE_BUILD_TYPE=Debug`、`cmake --build ROOT/build`、`ctest --test-dir ROOT/build --output-on-failure`（覆盖 `oop_tests` 与 `oop_demo`）。
  - `pre-push`：依次运行 `hygiene`（全量）、`contracts`（全量）、`format-check`（全量）、`lint`（全量），任一步失败即短路返回非零；全部通过后再运行 `test`。

### 5.2 `.pre-commit-config.yaml`
- 全部 `repo: local`、`language: python`、`entry: python scripts/...`（不依赖外部 hook 仓库克隆，不配置 `additional_dependencies` 故离线建 venv 即可；用托管 venv 的 `python` 避免 POSIX 系统只有 `python3` 而失败）。
- `default_install_hook_types: [pre-commit, pre-push]`，`default_stages: [pre-commit]`（或各 hook 显式 `stages`）。
- `pre-commit` 阶段：
  - `clang-format-check`：`files: '\.(c|h)$'`，调 `quality.py format-check`。
  - `contract-lint`：`files: '\.(c|h)$|^CMakeLists\.txt$'`，调 `quality.py contracts`。
  - `text-hygiene`：`types: [text]`，调 `quality.py hygiene`。
- `pre-push` 阶段：
  - `pre-push-quality`：`always_run: true`、`pass_filenames: false`，调 `quality.py pre-push`。
- 安装：文档说明在项目根运行一次 `pre-commit install`（自动按配置安装 pre-commit 与 pre-push 两类 hook）；若 `git config core.hooksPath` 非空则提示先清除。

### 5.3 CMake targets
`CMakeLists.txt` 追加 `set(CMAKE_EXPORT_COMPILE_COMMANDS ON)` 与可选 `find_package(Python3 COMPONENTS Interpreter QUIET)`：
- 找到 Python3 时添加自定义 targets：`format`、`format-check`、`lint`、`check-contracts`，均调用 `quality.py` 对应子命令（`check-contracts` 调 `check_contracts.py`），工作目录为源码根。
- 不进入默认 `all` 构建；找不到 Python3 时静默跳过，不影响纯 C 构建。

### 5.4 GitHub Actions（`.github/workflows/quality.yml`）
- `lint` job（`ubuntu-latest`）：
  - 用 `apt.llvm.org` 脚本安装 LLVM 23（`llvm.sh 23`），将 `clang-format-23` / `clang-tidy-23` 通过 `CLANG_FORMAT` / `CLANG_TIDY` 环境变量传给脚本（与本机 LLVM 23 主版本一致）。
  - 运行 `python3 scripts/test_check_contracts.py`、`python3 scripts/quality.py hygiene`、`python3 scripts/quality.py contracts`、`python3 scripts/quality.py format-check`、`python3 scripts/quality.py lint`。
- `build-test` matrix（`ubuntu-latest` 与 `windows-latest`）：
  - 显式 `cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug`（Ubuntu 直接有 gcc；Windows runner 将 MSYS2/mingw64 `bin` 前置到 PATH 获取 `gcc`），随后 `cmake --build build` 与 `ctest --test-dir build --output-on-failure`。

## 6. 测试与验证
- TDD：`scripts/test_check_contracts.py`（`unittest` + `tempfile`）先写失败测试，覆盖：允许的标准头/本地头通过、`<threads.h>`/`<stdatomic.h>`/越界本地头被拦截、`tests/` 引用 `oop_internal.h` 被拦截、扩展关键字在代码中被拦截但在注释与字符串字面量中不拦截、平台宏在 `src/`/`include/` 被拦截但 `tests/` 不拦截（契约规则限定范围）、`## __VA_ARGS__` 空白变体拦截、漏注册测试模块拦截、`CMakeLists.txt` 被改成 `CMAKE_C_EXTENSIONS ON` 或 `-std=gnu11` 拦截、`cmd` IMP typedef 缺失拦截。
- 钩子验证：`pre-commit run --all-files` 与 `pre-commit run --hook-stage pre-push --all-files` 全通过；并用临时违规改动验证 hook 确实返回非零。
- 项目回归：完整 Debug 构建零警告、`ctest` 全通过（含 `oop_demo`）、`oop_bench` 正确性自检通过。

## 7. 文档同步
- `README.md` 与 `README_zh.md`：新增代码质量章节（Scoop 安装 `mingw-mstorsjo-llvm-ucrt` 或 LLVM 23、装后重开终端刷新 PATH、`pre-commit install`、日常 format/lint 命令、CMake targets、CI 检查内容）。
- `AGENTS.md`：更新 `_cmd` → `cmd` 表述，在 Build and Test / Pre-Completion Checklist 加入 `pre-commit install`、`python scripts/quality.py pre-push` 或 CMake 质量 targets。
