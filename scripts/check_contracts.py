#!/usr/bin/env python3
"""Project-specific C11 and repository contract linter (stdlib only)."""

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# ISO C11 7.1.2 headers minus <threads.h> and <stdatomic.h> (single-threaded, no atomics).
STD_C11_HEADERS = frozenset({
    "assert.h", "complex.h", "ctype.h", "errno.h", "fenv.h", "float.h", "inttypes.h",
    "iso646.h", "limits.h", "locale.h", "math.h", "setjmp.h", "signal.h", "stdalign.h",
    "stdarg.h", "stdbool.h", "stddef.h", "stdint.h", "stdio.h", "stdlib.h", "stdnoreturn.h",
    "string.h", "tgmath.h", "time.h", "uchar.h", "wchar.h", "wctype.h",
})
PUBLIC_HEADER_INCLUDE = "oop/oop.h"
SUGAR_PUBLIC_HEADER_INCLUDE = "oop_sugar/oop_sugar.h"

_INCLUDE_ANGLE_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*<([^>\r\n]+)>', re.M)
_INCLUDE_QUOTE_RE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*"([^"\r\n]+)"', re.M)

_EXT_RE = re.compile(
    r"\b(?:typeof|__typeof__?|__attribute__|__declspec|__int128|__asm__?|asm)\b"
    r"|__builtin_[A-Za-z0-9_]*|__VA_OPT__"
)
_VA_ARGS_RE = re.compile(r"##\s*__VA_ARGS__")
_PLATFORM_RE = re.compile(
    r"\b(?:_WIN32|_WIN64|__linux__?|__unix__|__APPLE__|__MACH__|__FreeBSD__"
    r"|__CYGWIN__|__MINGW32__|__MINGW64__)\b"
)

_IMP_TYPEDEF_RE = re.compile(
    r"typedef\s+id\s*\(\s*\*IMP\s*\)\s*\(\s*id\s+self\s*,\s*Method\s+cmd\s*,"
    r"\s*const\s+id\s*\*\s*args\s*,\s*size_t\s+argc\s*\)\s*;"
)
_TEST_DEF_RE = re.compile(
    r"\bvoid\s+(oop_register_[A-Za-z0-9_]+)\s*\(\s*void\s*\)\s*\{"
)
_TEST_DECL_RE = re.compile(
    r"\bvoid\s+(oop_register_[A-Za-z0-9_]+)\s*\(\s*void\s*\)\s*;"
)
_TEST_CALL_RE = re.compile(r"\b(oop_register_[A-Za-z0-9_]+)\s*\(\s*\)\s*;")


def strip_c_comments(text: str) -> str:
    """Remove C // and /* */ comments while preserving string literals and newlines."""
    out = []
    n = len(text)
    i = 0
    state = "normal"
    while i < n:
        ch = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if state == "normal":
            if ch == "/" and nxt == "/":
                out.append("  ")
                i += 2
                state = "line"
                continue
            if ch == "/" and nxt == "*":
                out.append("  ")
                i += 2
                state = "block"
                continue
            if ch == '"':
                state = "string"
            elif ch == "'":
                state = "char"
            out.append(ch)
            i += 1
        elif state == "line":
            if ch == "\\" and (nxt == "\n" or (nxt == "\r" and text[i + 2 : i + 3] == "\n")):
                # Backslash line continuation keeps a // comment running on the next line.
                out.append("  " if nxt == "\n" else "  ")
                if nxt == "\n":
                    out.append("\n")
                    i += 2
                else:
                    out.append(" ")
                    out.append("\n")
                    i += 3
                continue
            if ch == "\n":
                out.append("\n")
                state = "normal"
            else:
                out.append(" ")
            i += 1
        elif state == "block":
            if ch == "*" and nxt == "/":
                out.append("  ")
                i += 2
                state = "normal"
            else:
                out.append("\n" if ch == "\n" else " ")
                i += 1
        else:  # string or char literal: keep verbatim, honor escapes
            out.append(ch)
            i += 1
            if ch == "\\" and i < n:
                out.append(text[i])
                i += 1
            elif (state == "string" and ch == '"') or (state == "char" and ch == "'"):
                state = "normal"
    return "".join(out)


def blank_c_literals(text: str) -> str:
    """Blank out contents of string/character literals, preserving quotes and newlines."""
    out = []
    n = len(text)
    i = 0
    state = "normal"
    while i < n:
        ch = text[i]
        if state == "normal":
            if ch == '"':
                state = "string"
            elif ch == "'":
                state = "char"
            out.append(ch)
            i += 1
        else:
            quote = '"' if state == "string" else "'"
            if ch == "\\" and i + 1 < n:
                nxt = text[i + 1]
                out.append(" ")
                out.append("\n" if nxt == "\n" else " ")
                i += 2
            elif ch == quote:
                out.append(ch)
                state = "normal"
                i += 1
            else:
                out.append("\n" if ch == "\n" else " ")
                i += 1
    return "".join(out)


def _line_of(text: str, offset: int) -> int:
    return text.count("\n", 0, offset) + 1


def _local_header_allowed(rel_path: str, header: str) -> bool:
    top = rel_path.split("/", 1)[0] if "/" in rel_path else ""
    if top == "src":
        return header.endswith(".h")
    if top == "include":
        return header.endswith(".h")
    if top == "tests":
        return header == "test_harness.h"
    if top == "bench":
        return header == "bench_harness.h"
    return False  # examples/ and any other directory: no quoted local headers


def check_source_text(rel_path: str, raw_text: str) -> list:
    """Check include boundaries, forbidden extensions and platform macros for one file."""
    rel = rel_path.replace("\\", "/")
    no_comments = strip_c_comments(raw_text)
    clean = blank_c_literals(no_comments)
    found = []  # (offset, message)

    core_no_sugar = rel.startswith("src/") or rel.startswith("include/oop/")

    for m in _INCLUDE_ANGLE_RE.finditer(no_comments):
        header = m.group(1).strip()
        if header == SUGAR_PUBLIC_HEADER_INCLUDE and core_no_sugar:
            found.append(
                (m.start(), f"header <{header}> is forbidden in core runtime code ({rel})")
            )
        elif header not in STD_C11_HEADERS and header not in (
            PUBLIC_HEADER_INCLUDE,
            SUGAR_PUBLIC_HEADER_INCLUDE,
        ):
            found.append((m.start(), f"header <{header}> is not an allowed C11/public header"))

    for m in _INCLUDE_QUOTE_RE.finditer(no_comments):
        header = m.group(1).strip()
        if header == SUGAR_PUBLIC_HEADER_INCLUDE and core_no_sugar:
            found.append(
                (m.start(), f'quoted header "{header}" is forbidden in core runtime code ({rel})')
            )
        elif header in (PUBLIC_HEADER_INCLUDE, SUGAR_PUBLIC_HEADER_INCLUDE):
            continue
        if "/" in header or "\\" in header or header.startswith(".."):
            found.append((m.start(), f'quoted include "{header}" must not use a path or ..'))
        elif not _local_header_allowed(rel, header):
            found.append((m.start(), f'quoted header "{header}" is not allowed in {rel}'))

    for m in _EXT_RE.finditer(clean):
        found.append((m.start(), f"compiler/C23 extension '{m.group(0)}' is forbidden in C11"))
    for m in _VA_ARGS_RE.finditer(clean):
        found.append((m.start(), "'##__VA_ARGS__' is forbidden (use standard C11 macros only)"))

    if rel.startswith("src/") or rel.startswith("include/"):
        for m in _PLATFORM_RE.finditer(clean):
            found.append((m.start(), f"platform macro '{m.group(0)}' is forbidden in {rel}"))

    found.sort(key=lambda item: item[0])
    return [f"{rel}:{_line_of(clean, pos)}: {msg}" for pos, msg in found]


def check_hygiene_text(rel_path: str, text: str) -> list:
    """Check trailing whitespace and final newline without caring about LF vs CRLF."""
    rel = rel_path.replace("\\", "/")
    is_md = rel.lower().endswith(".md")
    normalized = text.replace("\r\n", "\n")
    parts = normalized.split("\n")
    errors = []

    # All complete lines except a possible trailing empty string after final newline.
    complete_lines = parts[:-1]
    for lineno, line in enumerate(complete_lines, start=1):
        if is_md:
            if re.search(r"\t[ \t]*$", line):
                errors.append(f"{rel}:{lineno}: trailing tab whitespace")
        elif line.endswith(" ") or line.endswith("\t"):
            errors.append(f"{rel}:{lineno}: trailing whitespace")

    if text and not text.endswith("\n"):
        lineno = normalized.count("\n") + 1
        errors.append(f"{rel}:{lineno}: missing newline at end of file")
    return errors


def _read_utf8(path: Path) -> str:
    with open(path, "r", encoding="utf-8", errors="replace", newline="") as fh:
        return fh.read()


def _check_suite_registration(tests_dir: Path, main_path: Path, label: str) -> list:
    """Check one test suite directory against its own test_main.c."""
    main_label = f"{label}/test_main.c"
    if not tests_dir.is_dir() or not main_path.is_file():
        return [f"{label}: test_main.c or {label}/ directory is missing"]

    definitions = {}
    for path in sorted(tests_dir.glob("test_*.c")):
        if path.name == "test_main.c" or not path.is_file():
            continue
        code = strip_c_comments(_read_utf8(path))
        for m in _TEST_DEF_RE.finditer(code):
            name = m.group(1)
            definitions[name] = f"{label}/{path.name}:{_line_of(code, m.start())}"

    main_code = strip_c_comments(_read_utf8(main_path))
    declared = {m.group(1) for m in _TEST_DECL_RE.finditer(main_code)}
    called = {m.group(1) for m in _TEST_CALL_RE.finditer(main_code)}

    errors = []
    for name in sorted(definitions):
        loc = definitions[name]
        if name not in declared:
            errors.append(f"{loc}: {name} is not declared in {main_label}")
        if name not in called:
            errors.append(f"{loc}: {name} is not called in {main_label}")
    for name in sorted(declared - set(definitions)):
        errors.append(f"{main_label}:1: {name} is declared/called but has no test definition")
    for name in sorted(called - set(definitions)):
        errors.append(f"{main_label}:1: {name}() is called but has no test definition")
    return errors


def check_test_registration(root: Path) -> list:
    """Verify test registrations separately for core tests/ and optional tests/sugar/."""
    root = Path(root)
    core_dir = root / "tests"
    errors = _check_suite_registration(core_dir, core_dir / "test_main.c", "tests")
    sugar_dir = core_dir / "sugar"
    if sugar_dir.is_dir():
        errors.extend(
            _check_suite_registration(sugar_dir, sugar_dir / "test_main.c", "tests/sugar")
        )
    return errors


def public_headers_text(root: Path) -> str:
    """Concatenate all public headers under include/oop/ (umbrella header plus domain sub-headers)."""
    headers_dir = Path(root) / "include" / "oop"
    return "\n".join(_read_utf8(p) for p in sorted(headers_dir.glob("*.h")))


def check_imp_typedef(text: str) -> list:
    code = strip_c_comments(text)
    if _IMP_TYPEDEF_RE.search(code):
        return []
    return [
        "include/oop/: IMP typedef must be "
        "id (*)(id self, Method cmd, const id *args, size_t argc)"
    ]


def check_cmake_invariants(text: str) -> list:
    code = "\n".join(line.split("#", 1)[0] for line in text.splitlines())
    errors = []
    required = [
        (r"\bset\s*\(\s*CMAKE_C_STANDARD\s+11\b", "CMAKE_C_STANDARD 11"),
        (r"\bset\s*\(\s*CMAKE_C_EXTENSIONS\s+OFF\b", "CMAKE_C_EXTENSIONS OFF"),
        (re.escape("-Wall"), "-Wall"),
        (re.escape("-Wextra"), "-Wextra"),
        (re.escape("-Wpedantic"), "-Wpedantic"),
        (re.escape("-Werror"), "-Werror"),
    ]
    for pattern, label in required:
        if not re.search(pattern, code):
            errors.append(f"CMakeLists.txt:1: missing required setting: {label}")
    if "-std=gnu" in code:
        errors.append("CMakeLists.txt:1: '-std=gnu' is forbidden (use standard C11 only)")
    return errors


def _selected_source_files(argv: list) -> list:
    if not argv:
        out = subprocess.run(
            ["git", "ls-files", "-z", "*.c", "*.h"],
            cwd=ROOT,
            capture_output=True,
            check=True,
        ).stdout.decode("utf-8", errors="surrogateescape")
        rels = [r for r in out.split("\0") if r and (ROOT / r).is_file()]
        return sorted({r.replace("\\", "/") for r in rels})

    root_resolved = ROOT.resolve()
    rels = set()
    for arg in argv:
        p = Path(arg)
        abs_p = p.resolve() if p.is_absolute() else (ROOT / p).resolve()
        try:
            rel = abs_p.relative_to(root_resolved).as_posix()
        except ValueError:
            continue
        if rel.endswith((".c", ".h")) and abs_p.is_file():
            rels.add(rel)
    return sorted(rels)


def main(argv: list | None = None) -> int:
    args = list(sys.argv[1:] if argv is None else argv)
    rels = _selected_source_files(args)
    diagnostics = []
    for rel in rels:
        diagnostics.extend(check_source_text(rel, _read_utf8(ROOT / rel)))
    diagnostics.extend(check_test_registration(ROOT))
    diagnostics.extend(check_imp_typedef(public_headers_text(ROOT)))
    diagnostics.extend(check_cmake_invariants(_read_utf8(ROOT / "CMakeLists.txt")))

    for item in diagnostics:
        print(item, file=sys.stderr)
    if diagnostics:
        print(f"contract-check: {len(diagnostics)} issue(s)", file=sys.stderr)
        return 1
    print(f"contract-check: OK ({len(rels)} C/H files checked)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
