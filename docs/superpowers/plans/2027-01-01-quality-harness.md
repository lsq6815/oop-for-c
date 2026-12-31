# Code Quality Harness Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 为 oop-for-c 建立基于 clang-format、clang-tidy、项目专用 C11 契约 linter、pre-commit Git hooks、CMake 质量 targets 和 GitHub Actions 的统一工程化检查链，并将 IMP 形参名从 `_cmd` 统一改为 `cmd`。

**Architecture:** 配置与代码基线先行（`.clang-format` + `.clang-tidy` + `_cmd` → `cmd` + 6 处告警清理）；所有检查逻辑集中在纯 Python 标准库的 `scripts/quality.py`（统一入口与工具解析）和 `scripts/check_contracts.py`（纯函数规则检查）中；pre-commit 全用 `repo: local` 直接调用 Python 脚本，CMake 自定义 target 与 CI 复用同一入口。

**Tech Stack:** C11、CMake 3.20+（Ninja）、GCC 15.2、LLVM 23.1.8（Scoop `mingw-mstorsjo-llvm-ucrt`）、Python 3（仅标准库）、pre-commit 4.6.0、GitHub Actions。

**Spec:** `docs/superpowers/specs/2027-01-01-quality-harness-design.md`

## Global Constraints

- C 代码仍严格纯 C11 与标准库，`-std=c11 -Wall -Wextra -Wpedantic -Werror`、`CMAKE_C_EXTENSIONS OFF`；不引入 GNU 扩展、平台 API 或第三方 C 依赖。
- 所有 Python 脚本仅用标准库；不通过 `shell=True` 拼接命令字符串调用外部工具（路径可能含空格，一律传参数列表）。
- commit message 前缀只用 `feat: ...`、`fix: ...`、`test: ...`、`docs: ...`；按路径 `git add` / `git commit -- <paths>`，不混入无关文件、不提交 `build/` 或日志。
- `_cmd` → `cmd` 仅做词边界 `\b_cmd\b` 替换，读写文件必须保留原始行尾（`open(..., newline='')` 或二进制处理），不得顺手把 CRLF 改成 LF。
- 除 `_cmd` → `cmd` 的改名与计划明确列出的修改外，`src/` 与 `include/` 不得有其他绕过 clang-tidy 的变化；除计划中指定的局部带理由 `// NOLINT(...)` 外，不得用 NOLINT 压制可正常修复的告警。
- `.clang-tidy` 中保留开启 `bugprone-reserved-identifier`、`cert-dcl37-c`、`cert-dcl51-cpp`（不得关闭这三项）。
- 所有验证命令在仓库根运行；Windows PowerShell 下注意当前会话可能缺 Scoop LLVM 的 PATH，直接跑 Python 脚本（内部有 PATH 刷新回退）或子进程列表参数调用。

## Review Focus

1. **旧 shell 的 PATH 未刷新**：Scoop 刚装完 LLVM 后宿主进程仍持旧 `PATH`，`quality.py` 必须通过 Windows 注册表重读 PATH 找到 `clang-tidy.exe` / `clang-format.exe`（Task 1 单测模拟 `shutil.which` 返回 None、注册表目录含目标 exe 的情形）。
2. **字符串/注释误伤契约扫描**：`oop_fatal("... #include <windows.h> ...")`、注释里的 `/* typeof */` 不得触发禁则，而真正的 `#include <windows.h>`、`__attribute__` 代码必须被抓（Task 2 单测同时覆盖两种输入，且含 `\r\n` 换行）。
3. **CRLF 与行尾空白**：Windows `core.autocrlf=true` 检出 CRLF 时，`hygiene` 和契约检查不得把 `\r` 当行尾空白报错；非 Markdown 文件末尾多行空格/缺末尾换行必须被抓（Task 2 单测）。
4. **pre-push 短路语义**：format/lint/contracts 任一步失败时必须立刻返回非零且不运行 cmake/ctest；全部通过后才跑 build+ctest，且 ctest 失败也向上传递非零（Task 3 单测 mock `run_cmd` 验证调用序列）。
5. **钩子真实阻断违规改动**：pre-commit 配置不能只是“能跑过全绿”，还必须验证在暂存违规 C 文件（如 `#include <threads.h>` 或格式错误）时 `pre-commit run` 返回非零，清理后恢复全绿（Task 3 步骤验证）。

---

### Task 1: `_cmd` → `cmd` 改名、clang-format / clang-tidy 配置与基线清理

**Files:**
- Create: `.clang-format`, `.clang-tidy`
- Create: `scripts/quality.py`, `scripts/test_quality.py`
- Modify: `include/oop/oop.h`, `src/*.c`, `src/oop_internal.h`, `tests/*.c`, `bench/*.c`, `examples/person_demo.c`
- Modify: `AGENTS.md`, `README.md`, `README_zh.md`, `docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md`, `docs/superpowers/plans/2026-12-31-oop-c-runtime.md`
- Modify (按 lint 结果): `src/runtime.c`, `bench/bench_composite.c`, `bench/bench_harness.c`, `tests/test_abstract_values.c`, `tests/test_harness.c`

**Interfaces:**
- Consumes: 无（第一项任务）。
- Produces（供后续任务调用）：
  - `scripts/quality.py`：`ROOT: Path`、`tracked_files(suffixes: tuple[str, ...]) -> list[str]`、`find_tool(env_name: str, exe_name: str) -> str | None`、`run_cmd(args: list[str]) -> int`、`_windows_registry_path_dirs() -> list[str]`；CLI 子命令 `format`、`format-check`、`lint`（后续任务再挂接其余子命令）。

- [x] **Step 1: 写 `find_tool` / `tracked_files` 的失败单测**

在 `scripts/test_quality.py` 用 `unittest` 编写：
- `test_env_override_wins`：`CLANG_TIDY` 指向一个 `tempfile` 中真实创建的 `.exe` 文件时，`find_tool('CLANG_TIDY', 'clang-tidy.exe')` 返回该路径（即便 `shutil.which` 为 None）。
- `test_registry_fallback_on_windows`：mock `shutil.which` 返回 `None`、`os.name == 'nt'`（或直接 mock `_windows_registry_path_dirs` 返回临时目录字符串列表）且临时目录内有 `clang-tidy.exe`，`find_tool` 找到它并返回路径。
- `test_missing_tool_returns_none`：env 与 `shutil.which`、`_windows_registry_path_dirs` 都无结果时返回 `None`。
- `test_tracked_files_filters_existing_sources`：`tracked_files(('.c',))` 返回非空列表，元素均为 `src/`、`tests/`、`bench/` 或 `examples/` 下的 `.c` 相对路径且磁盘存在。

- [x] **Step 2: 跑单测确认失败**

Run: `python scripts/test_quality.py -v`
Expected: `ModuleNotFoundError` / `FileNotFoundError`（`quality.py` 尚不存在）。

- [x] **Step 3: 实现 `scripts/quality.py` 基础框架、`format`/`format-check`/`lint` 与单测通过**

要点：
- `find_tool`：先查 `os.environ.get(env_name)`（存在且 `is_file()` 才采用，若 env 设置但不存在则回退 `which` 或报错均可，优先回退并继续找）；再 `shutil.which(exe_name)`（Windows 同时试不带 `.exe` 的名字）；再遍历 `_windows_registry_path_dirs()` 拼接 `exe_name` 检查 `is_file()`。`_windows_registry_path_dirs` 在 `os.name != 'nt'` 时返回 `[]`，否则延迟 `import winreg` 读取 `HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Environment` 与 `HKCU\Environment` 的 `Path` 值并展开 `%...%` 环境变量，合并为目录字符串列表。
- `tracked_files`：用 `subprocess.run(['git', 'ls-files', '-z'], cwd=ROOT, capture_output=True, check=True)` 输出按 `utf-8` 解码后按 `\0` 切分，过滤后缀与 `Path(ROOT, f).is_file()`。
- `lint`：默认文件为 `tracked_files(('.c',))`（若用户传文件参数则只取其中 `.c` 且存在的文件）；用 `ThreadPoolExecutor(max_workers=min(8, os.cpu_count() or 4))` 并发执行 `[clang_tidy, file, '-warnings-as-errors=*', '--', '-std=c11', '-Iinclude', '-Isrc', '-Itests', '-Ibench']`（`cwd=ROOT`）。打印每个失败文件的完整 stdout/stderr，最后打印 `clang-tidy: checked N files, failed M files`；有失败返回 1。若无文件可跑返回 0。
- `format` / `format-check`：一次性把整个列表传给 `clang-format -i ...` 或 `clang-format --dry-run -Werror ...`（注意单批参数不过长，可分批 50 个文件），直接返回其退出码。

Run: `python scripts/test_quality.py -v`
Expected: 全部 PASS。

- [x] **Step 4: 写入 `.clang-format` 与 `.clang-tidy` 并执行 `_cmd` → `cmd` 改名**

`.clang-format` 完整内容：

```yaml
BasedOnStyle: LLVM
Language: Cpp
IndentWidth: 4
ContinuationIndentWidth: 4
TabWidth: 4
ColumnLimit: 100
UseTab: Never
BreakBeforeBraces: Attach
AllowShortIfStatementsOnASingleLine: WithoutElse
AllowShortFunctionsOnASingleLine: {Empty: true, Inline: true, Other: false}
AllowShortLoopsOnASingleLine: false
AllowShortBlocksOnASingleLine: Never
AlignConsecutiveMacros: {Enabled: true}
KeepEmptyLinesAtTheStartOfBlocks: false
```

`.clang-tidy` 完整内容（`Checks` 可写成逗号分隔单行或 YAML 折叠块，确保不含空格断词）：

```yaml
Checks: >-
  -*,
  clang-analyzer-*,
  bugprone-*,
  cert-*,
  portability-*,
  performance-*,
  -bugprone-signed-bitwise,
  -bugprone-easily-swappable-parameters,
  -bugprone-multi-level-implicit-pointer-conversion,
  -clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling,
  -cert-err33-c
HeaderFilterRegex: '(^|[/\\])(src|include|tests|bench|examples)[/\\].*$'
WarningsAsErrors: '*'
```
（YAML 折叠块会把换行变成空格，clang-tidy 的 `Checks` 支持空格或逗号分隔列表，已支持逗号+空格。）

用 Python 对 Step 4 Files 列出的 29 个文件做 `re.sub(r'\b_cmd\b', 'cmd', text)`（以 `open(..., encoding='utf-8', newline='')` 读写），断言替换后 `git grep -n -E '\b_cmd\b' -- .` 返回空。

Run:
- `python -c "..."`（校验无 `_cmd`）
- `python scripts/quality.py format`
- `python scripts/quality.py format-check`
Expected: `format-check` 退出码 0。

- [x] **Step 5: 验证改名后构建与测试通过，再跑 clang-tidy 收集剩余基线告警**

Run:
- `cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug`
- `cmake --build build`
- `ctest --test-dir build --output-on-failure`
- `python scripts/quality.py lint`

Expected: 构建与 `ctest` 全通过；`lint` 仅报告 Spec 4.4 列出的最多 6 处已知告警（`bugprone-implicit-widening-of-multiplication-result`、2 处 `clang-analyzer-deadcode.DeadStores`、`bugprone-not-null-terminated-result`、`performance-no-int-to-ptr`、`bugprone-command-processor`/`cert-env33-c`）。若 `_cmd` 残留导致 `bugprone-reserved-identifier` 等告警，先修正漏改文件。

- [x] **Step 6: 清理剩余告警并复跑全套验证（含 `oop_bench`）**

按 Spec 4.4 原则处理（先查看 `bench/bench_composite.c` 乘法行与 `bench/bench_harness.c` 的 `a`/`c` 上下文再决定最小正确改法；需要 NOLINT 时写清原因并保持行宽 ≤100，超出时把 `// NOLINT` 放前一行或格式化后确认仍在目标行生效——clang-format 对跨行 NOLINT 的位置需实测，若放上一行导致漏检则把注释放同行并将代码拆短）。

Run:
- `python scripts/quality.py format-check`
- `python scripts/quality.py lint`
- `cmake --build build`
- `ctest --test-dir build --output-on-failure`
- 构建并运行 `build-release` 的 `oop_bench`（或 `cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release && cmake --build build-release && ./build-release/oop_bench.exe --help` / 完整跑一遍，确认基准自检无失败且返回 0）。

Expected: 全部退出码 0，`lint` 输出 `failed 0 files`。

- [x] **Step 7: 提交**

```bash
git add -- .clang-format .clang-tidy scripts/quality.py scripts/test_quality.py include src tests bench examples AGENTS.md README.md README_zh.md docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md docs/superpowers/plans/2026-12-31-oop-c-runtime.md
git commit -m "feat: add clang format and tidy baseline with cmd parameter rename" -- .clang-format .clang-tidy scripts/quality.py scripts/test_quality.py include src tests bench examples AGENTS.md README.md README_zh.md docs/superpowers/specs/2026-12-31-oop-c-runtime-design.md docs/superpowers/plans/2026-12-31-oop-c-runtime.md
```

---

### Task 2: 项目契约 linter 与 `quality.py` 其余子命令（TDD）

**Files:**
- Create: `scripts/check_contracts.py`, `scripts/test_check_contracts.py`
- Modify: `scripts/quality.py`, `scripts/test_quality.py`

**Interfaces:**
- Consumes: Task 1 的 `quality.py` `ROOT`、`tracked_files`、`run_cmd`、`format-check`、`lint`。
- Produces:
  - `check_contracts.py`：`strip_c_comments(text: str) -> str`、`blank_c_literals(text: str) -> str`、`check_hygiene_text(rel_path: str, text: str) -> list[str]`、`check_source_text(rel_path: str, raw_text: str) -> list[str]`、`check_test_registration(root: Path) -> list[str]`、`check_imp_typedef(text: str) -> list[str]`、`check_cmake_invariants(text: str) -> list[str]`、`main(argv: list[str] | None = None) -> int`。
  - `quality.py` 新增子命令：`contracts`、`hygiene`、`test`、`pre-push`。

- [x] **Step 1: 写 `check_contracts.py` 与 `hygiene` 的失败测试**

`scripts/test_check_contracts.py`（`unittest`）测试用例与精确断言：
1. `test_std_headers_and_local_headers_pass`：`src/foo.c` 含 `#include "oop_internal.h"`、`<stdio.h>`、`<oop/oop.h>` 返回 `[]`；`tests/t.c` 含 `"test_harness.h"`、`<string.h>` 返回 `[]`；`bench/b.c` 含 `"bench_harness.h"` 返回 `[]`。
2. `test_banned_std_headers_caught`：`<threads.h>`、`<stdatomic.h>` 在任意目录均被拦截。
3. `test_header_boundary_violations_caught`：`tests/t.c` 含 `#include "oop_internal.h"` 或 `#include "../src/oop_internal.h"` 被拦截；`examples/e.c` 含 `#include "test_harness.h"` 被拦截；未知 `<windows.h>` 被拦截。
4. `test_comments_and_strings_do_not_trigger`：`src/a.c` 含 `/* __attribute__((x)) _WIN32 */` 和字符串 `"#include <windows.h> typeof __VA_OPT__"` 返回 `[]`。
5. `test_extensions_and_platform_macros_caught`：`src/a.c` 分别对 `typeof(int) x;`、`__attribute__((noreturn))`、`## __VA_ARGS__`、`__VA_OPT__(,)`、`__int128 v;`、`__builtin_trap();`、`#ifdef _WIN32` 产生非空结果；同样 `_WIN32` 出现在 `tests/a.c` 不产生平台宏告警（头文件检查不受此行影响）。
6. `test_crlf_input_handled`：CRLF 拼接的合法 `src/a.c` 返回 `[]` 且行号正确指向真实违规行。
7. `test_hygiene_rules`：`check_hygiene_text('a.c', 'int x;  \n')` 非空；`check_hygiene_text('a.c', 'int x;\r\n')` 为空；`check_hygiene_text('README.md', 'a  \n')` 为空；`check_hygiene_text('a.c', 'int x;')`（缺末尾换行）非空。
8. `test_test_registration_detection`：在 `tempfile.TemporaryDirectory()` 建 `tests/test_a.c`（定义 `void oop_register_alpha_tests(void) { }`）和 `tests/test_main.c`：
   - `test_main.c` 无声明/调用 → `check_test_registration` 非空；
   - 补齐声明和 `register_all_tests` 中的调用 → 返回 `[]`。
9. `test_cmake_and_imp_typedef_rules`：合法 CMake 文本返回 `[]`；`set(CMAKE_C_EXTENSIONS ON)` 或 `-std=gnu11` 返回非空；含 `typedef id (*IMP)(id self, Method cmd, const id *args, size_t argc);` 返回 `[]`，把 `cmd` 改回 `_cmd` 返回非空。

Run: `python scripts/test_check_contracts.py -v`
Expected: FAIL（模块不存在）。

- [x] **Step 2: 实现 `scripts/check_contracts.py`**

实现要点：
- `strip_c_comments`：逐字符状态机（normal / line-comment / block-comment / string / char），处理 `\\` 转义与 `//` 后反斜杠续行（反斜杠+换行保持在 line comment 状态），所有换行符原样保留，被剥掉的字符替换为空格以保证行列偏移不变。
- `blank_c_literals`：输入视为已去注释文本，把 `"..."` 与 `'...'` 内部（除 `\n` 外的字符）替换为空格，保留引号本身，避免字符串内的 `"` 转义误判。
- `check_source_text`：
  - 用 `strip_c_comments(raw_text)` 匹配 `^[ \t]*#[ \t]*include[ \t]*([<"])([^>"]+)[>"]`（`re.M`），检查尖括号头是否在 C11 白名单或等于 `oop/oop.h`；引号头不含 `/`（允许简单文件名如 `oop_internal.h`，禁止 `../` 与任何目录路径）且按目录规则存在/允许。
  - 用 `blank_c_literals(strip_c_comments(raw_text))` 搜索禁则正则并计算行号 `clean.count('\n', 0, m.start()) + 1`。
  - 平台宏正则只在 `rel_path` 以 `src/` 或 `include/` 开头（先把 `\` 归一为 `/`）时启用。
- `check_hygiene_text`：统一把 `\r\n` 视为换行后逐行检查（不修改文件）；非 `.md` 行匹配 `[ \t]+$` 报错；`.md` 也检查除 Markdown 两个及以上空格换行外的 tab/多余空白（简单规则：`.md` 仅在行尾含 `\t` 时报行尾空白）；非空文件末尾没有 `\n` 报错。
- `check_test_registration`：按接口定义用 `strip_c_comments` 后正则提取定义（要求后跟 `{`）、`test_main.c` 声明（后跟 `;`）与调用（`oop_register_<name>(` 出现且非声明），双向集合比较（在 `test_main.c` 声明但没有任何 `.c` 定义的也算错误）。
- `main`：参数为空时处理 `git ls-files` 的全部 `.c`/`.h`；否则仅处理传入参数里属于仓库内且存在的 `.c`/`.h`（路径统一相对 `ROOT` 转为 POSIX 分隔符）。无论文件列表如何，都额外执行 `check_test_registration(ROOT)`、`check_imp_typedef`（读 `include/oop/oop.h`）和 `check_cmake_invariants`（读 `CMakeLists.txt`）。诊断输出到 stderr，格式 `path:line: message`，末尾打印总计，失败返回 1。

Run: `python scripts/test_check_contracts.py -v`
Expected: 全部 PASS。

- [x] **Step 3: 先写 `quality.py` 新子命令与短路逻辑的测试，再实现**

在 `scripts/test_quality.py` 追加测试：
- `test_pre_push_short_circuits_on_lint_failure`：mock `quality.py` 内部各步骤函数（或将 pre-push 拆成 `run_pre_push_steps(run_cmd_fn)` 纯调度函数并 mock 各子命令函数返回非零）验证 `format-check` 失败后不再调用 `lint`、`test`。
- `test_pre_push_runs_test_after_quality_passes`：各质量步骤返回 0 时按顺序调用 `test` 且把 `test` 的退出码作为返回值。
- `test_cli_subcommands_dispatch`：调用 `quality.py` 的 `main(['contracts'])` / `main(['hygiene'])`（用临时或真实仓库文件 mock）验证退出码。

在 `scripts/quality.py` 实现：
- `contracts` 子命令：调 `check_contracts.main(files)`（同目录 `import check_contracts`）。
- `hygiene` 子命令：对默认 git 跟踪的文本扩展文件（`.c/.h/.py/.cmake/.yml/.yaml/.md/.txt` 及 `CMakeLists.txt`）或传入文件，读文本调用 `check_hygiene_text` 输出 `path:line: msg`（行号由函数返回或直接在 `quality.py` 用 `check_hygiene_text` 的行号格式，保持统一即可）。
- `test` 子命令：依次 `run_cmd(['cmake', '-S', str(ROOT), '-B', str(ROOT / 'build'), '-DCMAKE_BUILD_TYPE=Debug'])`、`run_cmd(['cmake', '--build', str(ROOT / 'build')])`、`run_cmd(['ctest', '--test-dir', str(ROOT / 'build'), '--output-on-failure'])`，前一步非零即短路返回。
- `pre-push` 子命令：依次调用本进程函数 `contracts([])`、`format-check`（全量）、`lint([])`、`test([])`（`hygiene` 在全量 pre-push 中也先跑），任一步非零立即返回非零。
- `all` 子命令（可选便利项）：跑 `hygiene` + `contracts` + `format-check` + `lint`（不含 build/ctest）。

Run:
- `python scripts/test_check_contracts.py -v`
- `python scripts/test_quality.py -v`
- `python scripts/quality.py contracts`
- `python scripts/quality.py hygiene`
- `python scripts/quality.py pre-push`
Expected: 单测全 PASS；真实仓库的 `contracts` 和 `hygiene` 对当前文件退出码为 0（若有既有空白/契约违规，按规则最小修正既有文件并确认测试）；`pre-push` 全量通过。

- [x] **Step 4: 提交**

```bash
git add -- scripts/check_contracts.py scripts/test_check_contracts.py scripts/quality.py scripts/test_quality.py
git commit -m "feat: add project C11 contract linter and quality runner commands" -- scripts/check_contracts.py scripts/test_check_contracts.py scripts/quality.py scripts/test_quality.py
```

---

### Task 3: CMake 质量 targets 与 pre-commit hooks（含阻断实测）

**Files:**
- Modify: `CMakeLists.txt`
- Create: `.pre-commit-config.yaml`

**Interfaces:**
- Consumes: `python scripts/quality.py` 的 `format`、`format-check`、`lint`、`contracts`、`hygiene`、`pre-push` 子命令。
- Produces:
  - CMake targets：`format`、`format-check`、`lint`、`check-contracts`（Python3 可用时存在）。
  - 仓库 Git hooks：安装后 `.git/hooks/pre-commit` 与 `.git/hooks/pre-push` 由 pre-commit 生成并生效。

- [x] **Step 1: 在 `CMakeLists.txt` 添加 CMake 配置导出与质量 targets 并验证**

在 `CMakeLists.txt` 末尾追加：

```cmake
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
  add_custom_target(format
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/quality.py" format
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_custom_target(format-check
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/quality.py" format-check
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_custom_target(lint
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/quality.py" lint
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_custom_target(check-contracts
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_contracts.py"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
```

Run:
- `cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug`
- `cmake --build build --target format-check`
- `cmake --build build --target check-contracts`
- `cmake --build build`
Expected: 全部退出码 0。

- [x] **Step 2: 写全本地 `.pre-commit-config.yaml`**

```yaml
default_install_hook_types: [pre-commit, pre-push]
default_stages: [pre-commit]

repos:
  - repo: local
    hooks:
      - id: clang-format-check
        name: clang-format check
        language: system
        entry: python scripts/quality.py format-check
        files: '\.(c|h)$'
      - id: contract-lint
        name: project C11 contract check
        language: system
        entry: python scripts/quality.py contracts
        files: '\.(c|h)$|^CMakeLists\.txt$'
      - id: text-hygiene
        name: text whitespace hygiene
        language: system
        entry: python scripts/quality.py hygiene
        types: [text]
      - id: pre-push-quality
        name: full quality, build and ctest before push
        language: system
        entry: python scripts/quality.py pre-push
        always_run: true
        pass_filenames: false
        stages: [pre-push]
```

- [x] **Step 3: 安装 hooks 并跑两个 stage 的实测**

先确认 `git config --get core.hooksPath` 为空；若非空则先记录并向用户报告，不擅自覆盖用户配置（本仓库实测为空）。
Run:
- `pre-commit install`
- `pre-commit validate-config`
- `pre-commit run --all-files`
- `pre-commit run --hook-stage pre-push --all-files`
Expected: 全部 Passed（pre-push 会完整跑一遍 build + ctest）。

- [x] **Step 4: 负向测试——确认 hook 真的会阻断违规文件**

用临时分支式操作（不留下残余文件、不污染暂存区）：
1. 新建临时文件 `tests/tmp_hook_negative_probe.c`，内容为故意格式错误且包含 `#include <threads.h>` 的代码；`git add` 该文件（仅此一个文件，执行前确认 `git status --short` 无其他已暂存文件，如有已暂存文件则改用 `git diff --cached` 备份后恢复，或改用 `pre-commit run --files tests/tmp_hook_negative_probe.c` 不必 `git add`——**优先用 `pre-commit run --files ...` 直接对未暂存临时文件跑指定 hook，零暂存区风险**）。
2. Run: `pre-commit run clang-format-check --files tests/tmp_hook_negative_probe.c` 与 `pre-commit run contract-lint --files tests/tmp_hook_negative_probe.c`
Expected: 两者退出码均非零（Blocked/Failed）。
3. 删除该临时文件，确认 `git status --short` 干净。

- [x] **Step 5: 提交**

```bash
git add -- CMakeLists.txt .pre-commit-config.yaml
git commit -m "feat: add CMake quality targets and local pre-commit hooks" -- CMakeLists.txt .pre-commit-config.yaml
```

---

### Task 4: GitHub Actions CI 与文档同步、全量收尾验证

**Files:**
- Create: `.github/workflows/quality.yml`
- Modify: `README.md`, `README_zh.md`, `AGENTS.md`

**Interfaces:**
- Consumes: `scripts/quality.py`、`scripts/test_check_contracts.py` 的所有 CLI 用法。
- Produces: 推送后 GitHub 上自动运行的 `quality.yml`（`lint` 与 `build-test` 两个 job）。

- [x] **Step 1: 编写 `.github/workflows/quality.yml`**

要点：
- `on: [push, pull_request]`（或 `push: branches: [main]` + `pull_request`）。
- `lint` job（`runs-on: ubuntu-latest`）：
  - `actions/checkout@v4`（或当前稳定主版本 `v4`）。
  - `actions/setup-python@v5`（`python-version: '3.x'`）。
  - 安装 LLVM 23：使用 `apt.llvm.org` 官方脚本（`wget -qO- https://apt.llvm.org/llvm.sh | sudo -E bash -s 23`），然后导出环境变量 `CLANG_FORMAT: clang-format-23`、`CLANG_TIDY: clang-tidy-23`（注意 LLVM 23 官方源包名是 `clang-format-23` / `clang-tidy-23`；`llvm.sh` 安装后 `update-alternatives` 或 `/usr/bin` 下应有带 `-23` 后缀的可执行文件，若实际路径不同在 CI 步骤用 `ls /usr/bin/clang-*` 自检并指向真实文件路径）。
  - 依次执行：
    - `python3 scripts/test_check_contracts.py -v`
    - `python3 scripts/test_quality.py -v`
    - `python3 scripts/quality.py hygiene`
    - `python3 scripts/quality.py contracts`
    - `python3 scripts/quality.py format-check`
    - `python3 scripts/quality.py lint`
- `build-test` job，`strategy.matrix.os: [ubuntu-latest, windows-latest]`：
  - `actions/checkout@v4`。
  - 配置命令使用 Ninja + GCC：Linux 直接用 `cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug`；Windows 步骤先用 bash 或 PowerShell 找到 mingw64 的 `gcc.exe`（GitHub `windows-latest` 自带 `C:\msys64\mingw64\bin` 或 `mingw32`，步骤中将该目录 prepend 到 `$env:GITHUB_PATH`），再运行相同 CMake 配置、`cmake --build build` 和 `ctest --test-dir build --output-on-failure`。
- YAML 中不得含语法错误；用 Python（可复用 pre-commit 依赖的 yaml 解析器，或用 `pre-commit validate-config` 之外的方式验证，例如 `python -c "import sys; sys.path.insert(0, ...)"` 或直接 `pip` 不装新包——pre-commit 自带 `ruamel`/`yaml` 模块可直接 import 验证）解析该 YAML 文件确认合法。注意若用 PyYAML/`ruamel` 解析，`on:` 键在 YAML 1.1 会被解析成布尔 `True`，不影响语法合法性验证。

- [x] **Step 2: 更新 README.md、README_zh.md、AGENTS.md**

- `README_zh.md` 与 `README.md`：在“格式化运行脚本 / Pretty output runner scripts”附近新增“代码质量与 Git hooks / Code quality and Git hooks”小节：
  - 依赖：Python 3、pre-commit、LLVM 23（Scoop 安装命令 `scoop install mingw-mstorsjo-llvm-ucrt` 或任意 LLVM 23 工具链）；安装 LLVM 后**重开终端**刷新 PATH。
  - 初始化：`pre-commit install`（一次性安装 commit 与 push 两类钩子）。
  - 日常命令表格：`python scripts/quality.py format`（写回格式化）、`format-check`、`lint`（全量 clang-tidy）、`contracts`、`pre-push`（全量质量 + build + ctest）、`python scripts/test_check_contracts.py` / `python scripts/test_quality.py`（脚本自测）。
  - CMake targets 说明：`format`、`format-check`、`lint`、`check-contracts`（不影响默认构建，纯 C 构建无需 Python）。
  - 说明 hook 规则与如何临时跳过（`git commit --no-verify` / `git push --no-verify` 仅限特殊紧急情况）以及 CI 内容。
- `AGENTS.md`：
  - 保持已有硬约束表述不变（Task 1 已把 `_cmd` 改为 `cmd`）。
  - 在 `## Build and Test` 或其后加 `## Code Quality Tooling` 小节：列出上述脚本与 CMake targets、pre-commit 两阶段分工（commit 快检改动文件、push 全量质量 + ctest）、契约 linter 检查项简述（标准 C11 头白名单且禁 `threads.h`/`stdatomic.h`、公开头边界、禁 GNU 扩展与平台宏、测试模块自动核对注册）、以及 pre-completion 必须跑 `python scripts/quality.py pre-push`（或等价的 `ctest` + `quality.py` 检查）。
  - 在 `## Pre-Completion Checklist` 中加一项：新代码已通过 `format-check`、`contracts` 和 `lint`。
  - 英文与 AGENTS.md 现有语言保持一致（AGENTS.md 当前是英文，新增小节写英文）。

- [x] **Step 3: 全量收尾验证（最终证据）**

Run（仓库根）:
- `python scripts/test_check_contracts.py -v`
- `python scripts/test_quality.py -v`
- `python scripts/quality.py hygiene`
- `python scripts/quality.py contracts`
- `python scripts/quality.py format-check`
- `python scripts/quality.py lint`
- `python scripts/quality.py pre-push`（内部已含 build + ctest 全量，含 `oop_demo`）
- `pre-commit run --all-files`
- `git status --short`

Expected: 所有命令退出码 0，`git status` 干净（除待提交的 Task 4 文件外无垃圾文件）。

- [x] **Step 4: 提交**

```bash
git add -- .github/workflows/quality.yml README.md README_zh.md AGENTS.md
git commit -m "feat: add quality CI workflow and document harness" -- .github/workflows/quality.yml README.md README_zh.md AGENTS.md
```
