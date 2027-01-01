"""Unit tests for scripts/check_contracts.py (stdlib only)."""

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_contracts as cc  # noqa: E402


class HeaderRuleTests(unittest.TestCase):
    def test_std_headers_and_local_headers_pass(self) -> None:
        self.assertEqual(
            cc.check_source_text('src/foo.c', '#include "oop_internal.h"\n#include <stdio.h>\n#include <oop/oop.h>\n'),
            [],
        )
        self.assertEqual(
            cc.check_source_text('tests/t.c', '#include "test_harness.h"\n#include <string.h>\n'),
            [],
        )
        self.assertEqual(
            cc.check_source_text('bench/b.c', '#include "bench_harness.h"\n'),
            [],
        )

    def test_quoted_public_header_allowed_everywhere(self) -> None:
        for folder in ("src/a.c", "tests/t.c", "bench/b.c", "examples/e.c"):
            self.assertEqual(cc.check_source_text(folder, '#include "oop/oop.h"\n'), [], folder)
        self.assertTrue(cc.check_source_text('tests/t.c', '#include "../include/oop/oop.h"\n'))

    def test_banned_std_headers_caught(self) -> None:
        for header in ("<threads.h>", "<stdatomic.h>"):
            for folder in ("src/a.c", "tests/t.c", "examples/e.c"):
                self.assertTrue(cc.check_source_text(folder, f"#include {header}\n"), (folder, header))

    def test_header_boundary_violations_caught(self) -> None:
        self.assertTrue(cc.check_source_text('tests/t.c', '#include "oop_internal.h"\n'))
        self.assertTrue(cc.check_source_text('tests/t.c', '#include "../src/oop_internal.h"\n'))
        self.assertTrue(cc.check_source_text('src/a.c', '#include "sub/thing.h"\n'))
        self.assertTrue(cc.check_source_text('examples/e.c', '#include "test_harness.h"\n'))
        self.assertTrue(cc.check_source_text('src/a.c', '#include <windows.h>\n'))


class ForbiddenTokenTests(unittest.TestCase):
    def test_comments_and_strings_do_not_trigger(self) -> None:
        text = (
            "/* __attribute__((x)) _WIN32 typeof __int128 */\n"
            '// #include <windows.h>\n'
            'const char *s = "#include <windows.h> typeof __VA_OPT__ ##__VA_ARGS__ _WIN32";\n'
            "const char c = '\\\"';\n"
        )
        self.assertEqual(cc.check_source_text('src/a.c', text), [])

    def test_line_continuation_comment_does_not_trigger(self) -> None:
        text = "// comment \\\n   __attribute__((x)) _WIN32\nint ok;\n"
        self.assertEqual(cc.check_source_text('src/a.c', text), [])

    def test_extensions_and_platform_macros_caught(self) -> None:
        snippets = [
            "typeof(int) x;",
            "__attribute__((noreturn)) void f(void);",
            "#define M(...) x ## __VA_ARGS__",
            "#define N(...) __VA_OPT__(,)",
            "__int128 v;",
            "__builtin_trap();",
            "__declspec(dllexport) void f(void);",
            "#ifdef _WIN32\n#endif\n",
            "#if defined(__linux__)\n#endif\n",
        ]
        for snippet in snippets:
            self.assertTrue(cc.check_source_text('src/a.c', snippet + "\n"), snippet)
        self.assertEqual(cc.check_source_text('tests/a.c', "#ifdef _WIN32\n#endif\n"), [])

    def test_crlf_input_handled_and_line_numbered(self) -> None:
        good = '#include <stdio.h>\r\n#include "oop_internal.h"\r\nint x;\r\n'
        self.assertEqual(cc.check_source_text('src/a.c', good), [])
        bad = good + '#include <threads.h>\r\n'
        errors = cc.check_source_text('src/a.c', bad)
        self.assertEqual(len(errors), 1)
        self.assertTrue(errors[0].startswith('src/a.c:4:'), errors)


class HygieneTests(unittest.TestCase):
    def test_hygiene_rules(self) -> None:
        self.assertTrue(cc.check_hygiene_text('a.c', 'int x;  \n'))
        self.assertEqual(cc.check_hygiene_text('a.c', 'int x;\r\n'), [])
        self.assertEqual(cc.check_hygiene_text('README.md', 'a  \n'), [])
        self.assertTrue(cc.check_hygiene_text('README.md', 'a\t\n'))
        self.assertTrue(cc.check_hygiene_text('a.c', 'int x;'))
        self.assertEqual(cc.check_hygiene_text('a.c', ''), [])


class RepoInvariantTests(unittest.TestCase):
    def test_test_registration_detection(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tests = root / "tests"
            tests.mkdir()
            (tests / "test_a.c").write_text(
                "void oop_register_alpha_tests(void) { }\n", encoding="utf-8"
            )
            main_c = tests / "test_main.c"
            main_c.write_text("int main(void) { return 0; }\n", encoding="utf-8")
            self.assertTrue(cc.check_test_registration(root))

            main_c.write_text(
                "void oop_register_alpha_tests(void);\n"
                "static void register_all_tests(void) {\n"
                "    oop_register_alpha_tests();\n"
                "}\n",
                encoding="utf-8",
            )
            self.assertEqual(cc.check_test_registration(root), [])

    def test_cmake_and_imp_typedef_rules(self) -> None:
        good_cmake = (
            "set(CMAKE_C_STANDARD 11)\n"
            "set(CMAKE_C_EXTENSIONS OFF)\n"
            "target_compile_options(oop PRIVATE -Wall -Wextra -Wpedantic -Werror)\n"
        )
        self.assertEqual(cc.check_cmake_invariants(good_cmake), [])
        self.assertTrue(cc.check_cmake_invariants(good_cmake.replace("OFF", "ON")))
        self.assertTrue(cc.check_cmake_invariants(good_cmake + "-std=gnu11\n"))

        good_imp = "typedef id (*IMP)(id self, Method cmd, const id *args, size_t argc);"
        self.assertEqual(cc.check_imp_typedef(good_imp), [])
        self.assertTrue(cc.check_imp_typedef(good_imp.replace("Method cmd", "Method _cmd")))

    def test_sugar_header_include_rules(self) -> None:
        self.assertEqual(cc.SUGAR_PUBLIC_HEADER_INCLUDE, "oop_sugar/oop_sugar.h")
        allowed_dirs = (
            "tests/a.c",
            "tests/sugar/a.c",
            "bench/b.c",
            "examples/e.c",
            "include/oop_sugar/oop_sugar.h",
        )
        for rel in allowed_dirs:
            self.assertEqual(cc.check_source_text(rel, "#include <oop_sugar/oop_sugar.h>\n"), [], rel)
            self.assertEqual(cc.check_source_text(rel, '#include "oop_sugar/oop_sugar.h"\n'), [], rel)
        forbidden_core_paths = (
            "src/core/a.c",
            "src/stdlib/a.c",
            "src/a.c",
            "include/oop/oop.h",
            "include/oop/oop_types.h",
        )
        for rel in forbidden_core_paths:
            self.assertTrue(cc.check_source_text(rel, "#include <oop_sugar/oop_sugar.h>\n"), rel)
            self.assertTrue(cc.check_source_text(rel, '#include "oop_sugar/oop_sugar.h"\n'), rel)
        self.assertEqual(cc.check_source_text("tests/sugar/a.c", '#include "test_harness.h"\n'), [])
        self.assertTrue(cc.check_source_text("tests/a.c", "#include <oop_sugar/private.h>\n"))
        self.assertTrue(cc.check_source_text("tests/a.c", '#include "sub/oop_sugar.h"\n'))
        self.assertTrue(cc.check_source_text("tests/a.c", "#include <oop/oop_array.h>\n"))
        self.assertTrue(
            cc.check_source_text("include/oop_sugar/oop_sugar.h", "#ifdef _WIN32\n#endif\n")
        )

    def test_dual_suite_test_registration_valid_cases(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tests = root / "tests"
            tests.mkdir()
            (tests / "test_core.c").write_text(
                "void oop_register_alpha_tests(void) { }\n", encoding="utf-8"
            )
            (tests / "test_main.c").write_text(
                "void oop_register_alpha_tests(void);\n"
                "static void register_all_tests(void) {\n"
                "    oop_register_alpha_tests();\n"
                "}\n",
                encoding="utf-8",
            )
            # No tests/sugar directory: legacy core-only tree must still pass.
            self.assertEqual(cc.check_test_registration(root), [])

            sugar = tests / "sugar"
            sugar.mkdir()
            (sugar / "test_sugar.c").write_text(
                "void oop_register_sugar_alpha_tests(void) { }\n", encoding="utf-8"
            )
            (sugar / "test_main.c").write_text(
                "void oop_register_sugar_alpha_tests(void);\n"
                "static void register_all_tests(void) {\n"
                "    oop_register_sugar_alpha_tests();\n"
                "}\n",
                encoding="utf-8",
            )
            self.assertEqual(cc.check_test_registration(root), [])

    def test_sugar_suite_registration_missing_from_sugar_main(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tests = root / "tests"
            sugar = tests / "sugar"
            sugar.mkdir(parents=True)
            (tests / "test_main.c").write_text("int main(void) { return 0; }\n", encoding="utf-8")
            (sugar / "test_sugar.c").write_text(
                "void oop_register_sugar_missing_tests(void) { }\n", encoding="utf-8"
            )
            (sugar / "test_main.c").write_text("int main(void) { return 0; }\n", encoding="utf-8")
            errors = cc.check_test_registration(root)
            self.assertTrue(errors, errors)
            self.assertTrue(any("tests/sugar/" in e for e in errors), errors)

    def test_cross_suite_test_registration_caught(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tests = root / "tests"
            sugar = tests / "sugar"
            sugar.mkdir(parents=True)
            (tests / "test_core.c").write_text(
                "void oop_register_alpha_tests(void) { }\n", encoding="utf-8"
            )
            (sugar / "test_sugar.c").write_text(
                "void oop_register_sugar_alpha_tests(void) { }\n", encoding="utf-8"
            )
            (tests / "test_main.c").write_text(
                "void oop_register_alpha_tests(void);\n"
                "void oop_register_sugar_alpha_tests(void);\n"
                "static void register_all_tests(void) {\n"
                "    oop_register_alpha_tests();\n"
                "    oop_register_sugar_alpha_tests();\n"
                "}\n",
                encoding="utf-8",
            )
            (sugar / "test_main.c").write_text(
                "void oop_register_sugar_alpha_tests(void);\n"
                "void oop_register_alpha_tests(void);\n"
                "static void register_all_tests(void) {\n"
                "    oop_register_sugar_alpha_tests();\n"
                "    oop_register_alpha_tests();\n"
                "}\n",
                encoding="utf-8",
            )
            self.assertTrue(cc.check_test_registration(root))

    def test_sugar_dir_without_main_reports_error(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tests = root / "tests"
            sugar = tests / "sugar"
            sugar.mkdir(parents=True)
            (tests / "test_main.c").write_text("int main(void) { return 0; }\n", encoding="utf-8")
            self.assertTrue(cc.check_test_registration(root))

    def test_imp_typedef_found_in_public_subheader(self) -> None:
        good_imp = "typedef id (*IMP)(id self, Method cmd, const id *args, size_t argc);"
        with tempfile.TemporaryDirectory() as tmp:
            inc_dir = Path(tmp) / "include" / "oop"
            inc_dir.mkdir(parents=True)
            (inc_dir / "oop.h").write_text('#include "oop_types.h"\n', encoding="utf-8")
            sub = inc_dir / "oop_types.h"
            sub.write_text(good_imp + "\n", encoding="utf-8")
            self.assertEqual(cc.check_imp_typedef(cc.public_headers_text(Path(tmp))), [])
            sub.write_text(good_imp.replace("Method cmd", "Method _cmd"), encoding="utf-8")
            self.assertTrue(cc.check_imp_typedef(cc.public_headers_text(Path(tmp))))


if __name__ == "__main__":
    unittest.main()
