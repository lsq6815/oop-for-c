#!/usr/bin/env python3
"""Unified quality commands for the repository (stdlib only).

Subcommands are used by local pre-commit hooks, CMake custom targets and CI.
"""

import concurrent.futures
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

TEXT_HYGIENE_SUFFIXES = (".c", ".h", ".py", ".cmake", ".yml", ".yaml", ".md", ".txt")


def run_cmd(args: list) -> int:
    """Run a command with cwd fixed to the repository root."""
    return subprocess.run([str(a) for a in args], cwd=ROOT).returncode


def tracked_files(suffixes: tuple) -> list:
    """Return sorted git-tracked files matching suffixes that exist on disk."""
    out = subprocess.run(
        ["git", "ls-files", "-z"], cwd=ROOT, capture_output=True, check=True
    ).stdout.decode("utf-8", errors="surrogateescape")
    files = []
    for rel in out.split("\0"):
        if not rel:
            continue
        if suffixes and not any(rel.endswith(s) for s in suffixes):
            continue
        if (ROOT / rel).is_file():
            files.append(rel.replace("\\", "/"))
    return sorted(files)


def _windows_registry_path_dirs() -> list:
    """Read Machine and User Path entries from the registry (fresh after installs)."""
    if os.name != "nt":
        return []
    import winreg

    dirs = []
    locations = [
        (winreg.HKEY_LOCAL_MACHINE, r"SYSTEM\CurrentControlSet\Control\Session Manager\Environment"),
        (winreg.HKEY_CURRENT_USER, r"Environment"),
    ]
    for root_key, subkey in locations:
        try:
            with winreg.OpenKey(root_key, subkey) as key:
                value, _ = winreg.QueryValueEx(key, "Path")
        except OSError:
            continue
        for entry in str(value).split(";"):
            expanded = os.path.expandvars(entry.strip())
            if expanded:
                dirs.append(expanded)
    return dirs


def find_tool(env_name: str, exe_name: str) -> str | None:
    """Locate an executable via env override, PATH, then refreshed Windows PATH."""
    override = os.environ.get(env_name)
    if override and Path(override).is_file():
        return override

    found = shutil.which(exe_name)
    if found:
        return found

    names = [exe_name]
    if not exe_name.lower().endswith(".exe"):
        names.append(exe_name + ".exe")
    for directory in _windows_registry_path_dirs():
        for name in names:
            candidate = Path(directory) / name
            if candidate.is_file():
                return str(candidate)
    return None


def _resolve_tool_or_report(env_name: str, exe_name: str, display_name: str) -> str | None:
    exe = find_tool(env_name, exe_name)
    if exe is None:
        print(
            f"{display_name} not found. Install LLVM 23 (e.g. "
            "`scoop install mingw-mstorsjo-llvm-ucrt`), reopen the terminal to refresh "
            f"PATH, or set the {env_name} environment variable.",
            file=sys.stderr,
        )
    return exe


def _normalize_selected_files(files: list, suffixes: tuple) -> list:
    if not files:
        return tracked_files(suffixes)
    selected = []
    for f in files:
        p = Path(f)
        rel_path = p.resolve() if p.is_absolute() else (ROOT / p).resolve()
        try:
            rel = rel_path.relative_to(ROOT.resolve()).as_posix()
        except ValueError:
            continue
        if rel.endswith(suffixes) and rel_path.is_file():
            selected.append(rel)
    return sorted(set(selected))


def _batched(seq: list, size: int) -> list:
    return [seq[i : i + size] for i in range(0, len(seq), size)]


def cmd_format(files: list) -> int:
    return _run_clang_format(files, fix=True)


def cmd_format_check(files: list) -> int:
    return _run_clang_format(files, fix=False)


def _run_clang_format(files: list, fix: bool) -> int:
    exe = _resolve_tool_or_report("CLANG_FORMAT", "clang-format", "clang-format")
    if exe is None:
        return 1
    targets = _normalize_selected_files(files, (".c", ".h"))
    if not targets:
        return 0
    flag_args = ["-i"] if fix else ["--dry-run", "-Werror"]
    rc = 0
    for batch in _batched(targets, 50):
        code = run_cmd([exe, *flag_args, *batch])
        if code != 0:
            rc = code if code > 0 else 1
    return rc


def _run_one_clang_tidy(exe: str, file: str):
    cmd = [
        exe,
        file,
        "-warnings-as-errors=*",
        "--",
        "-std=c11",
        "-Iinclude",
        "-Isrc",
        "-Itests",
        "-Ibench",
    ]
    proc = subprocess.run(
        cmd, cwd=ROOT, capture_output=True, text=True, encoding="utf-8", errors="replace"
    )
    return file, proc.returncode, proc.stdout, proc.stderr


def cmd_lint(files: list) -> int:
    exe = _resolve_tool_or_report("CLANG_TIDY", "clang-tidy", "clang-tidy")
    if exe is None:
        return 1
    targets = _normalize_selected_files(files, (".c",))
    if not targets:
        print("clang-tidy: checked 0 files, failed 0 files")
        return 0
    workers = min(8, os.cpu_count() or 4)
    failures = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
        for file, rc, out, err in pool.map(lambda f: _run_one_clang_tidy(exe, f), targets):
            if rc != 0:
                failures.append((file, rc, out, err))
    for file, rc, out, err in sorted(failures):
        print(f"--- clang-tidy failed: {file} (exit {rc}) ---")
        if out:
            sys.stdout.write(out if out.endswith("\n") else out + "\n")
        if err:
            sys.stderr.write(err if err.endswith("\n") else err + "\n")
    print(f"clang-tidy: checked {len(targets)} files, failed {len(failures)} files")
    return 1 if failures else 0


def main(argv: list | None = None) -> int:
    args = list(sys.argv[1:] if argv is None else argv)
    if not args or args[0] in ("-h", "--help"):
        print(
            "Usage: python scripts/quality.py <command> [files...]\n\n"
            "Commands:\n"
            "  format         Rewrite formatting for C/H files\n"
            "  format-check   Check formatting without modifying files\n"
            "  lint           Run clang-tidy on C files\n"
        )
        return 0 if args else 2
    command, rest = args[0], args[1:]
    dispatch = {
        "format": cmd_format,
        "format-check": cmd_format_check,
        "lint": cmd_lint,
    }
    handler = dispatch.get(command)
    if handler is None:
        print(f"quality.py: unknown command: {command}", file=sys.stderr)
        return 2
    return handler(rest)


if __name__ == "__main__":
    sys.exit(main())
