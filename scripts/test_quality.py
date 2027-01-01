"""Unit tests for scripts/quality.py helpers."""

import contextlib
import io
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import quality  # noqa: E402


class FindToolTests(unittest.TestCase):
    def test_env_override_wins(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "custom-clang-tidy.exe"
            exe.write_text("stub", encoding="ascii")
            with mock.patch.dict(os.environ, {"CLANG_TIDY": str(exe)}, clear=False), mock.patch(
                "shutil.which", return_value=None
            ):
                self.assertEqual(quality.find_tool("CLANG_TIDY", "clang-tidy.exe"), str(exe))

    def test_registry_fallback_finds_tool(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "clang-tidy.exe"
            exe.write_text("stub", encoding="ascii")
            with mock.patch.dict(os.environ, {}, clear=True), mock.patch(
                "shutil.which", return_value=None
            ), mock.patch.object(
                quality, "_windows_registry_path_dirs", return_value=[tmp]
            ):
                self.assertEqual(quality.find_tool("CLANG_TIDY", "clang-tidy.exe"), str(exe))

    def test_env_override_command_name_resolved_via_which(self) -> None:
        def fake_which(name: str):
            return "/usr/bin/clang-tidy-23" if name == "clang-tidy-23" else None

        with mock.patch.dict(os.environ, {"CLANG_TIDY": "clang-tidy-23"}, clear=False), mock.patch(
            "shutil.which", side_effect=fake_which
        ):
            self.assertEqual(
                quality.find_tool("CLANG_TIDY", "clang-tidy"), "/usr/bin/clang-tidy-23"
            )

    def test_missing_tool_returns_none(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            with mock.patch.dict(os.environ, {}, clear=True), mock.patch(
                "shutil.which", return_value=None
            ), mock.patch.object(quality, "_windows_registry_path_dirs", return_value=[tmp]):
                self.assertIsNone(quality.find_tool("CLANG_TIDY", "clang-tidy.exe"))


class TrackedFilesTests(unittest.TestCase):
    def test_tracked_files_filters_existing_sources(self) -> None:
        files = quality.tracked_files((".c",))
        self.assertTrue(files)
        for f in files:
            self.assertTrue(f.endswith(".c"), f)
            self.assertFalse(Path(f).is_absolute(), f)
            self.assertTrue((quality.ROOT / f).is_file(), f)
        self.assertTrue(any(f.startswith("src/") for f in files))


class PipelineTests(unittest.TestCase):
    def test_cmd_test_short_circuits_on_build_failure(self) -> None:
        with mock.patch.object(quality, "run_cmd", side_effect=[0, 1, 0]) as run:
            self.assertEqual(quality.cmd_test([]), 1)
            self.assertEqual(run.call_count, 2)

    def test_cmd_test_propagates_ctest_failure(self) -> None:
        with mock.patch.object(quality, "run_cmd", side_effect=[0, 0, 7]) as run:
            self.assertEqual(quality.cmd_test([]), 7)
            self.assertEqual(run.call_count, 3)

    def test_pre_push_short_circuits_on_quality_failure(self) -> None:
        for failing_name in ("cmd_hygiene", "cmd_contracts", "cmd_format_check", "cmd_lint"):
            with self.subTest(failing=failing_name):
                mocks = {}
                for name in ("cmd_hygiene", "cmd_contracts", "cmd_format_check", "cmd_lint", "cmd_test"):
                    ret = 1 if name == failing_name else 0
                    mocks[name] = mock.MagicMock(return_value=ret)
                with mock.patch.multiple(quality, **mocks):
                    self.assertNotEqual(quality.cmd_pre_push([]), 0)
                    self.assertEqual(mocks["cmd_test"].call_count, 0)
                    if failing_name == "cmd_format_check":
                        self.assertEqual(mocks["cmd_lint"].call_count, 0)

    def test_pre_push_propagates_test_exit_code(self) -> None:
        with mock.patch.object(quality, "cmd_hygiene", return_value=0), mock.patch.object(
            quality, "cmd_contracts", return_value=0
        ), mock.patch.object(quality, "cmd_format_check", return_value=0), mock.patch.object(
            quality, "cmd_lint", return_value=0
        ), mock.patch.object(
            quality, "cmd_test", return_value=5
        ):
            self.assertEqual(quality.cmd_pre_push([]), 5)

    def test_cli_dispatches_new_subcommands(self) -> None:
        for name in ("contracts", "hygiene", "test", "pre-push", "all", "docs"):
            attr = "cmd_" + name.replace("-", "_")
            with mock.patch.object(quality, attr, return_value=0) as handler:
                self.assertEqual(quality.main([name]), 0, name)
                handler.assert_called_once_with([])

    def test_cmd_docs_invokes_doxygen_on_project_config(self) -> None:
        with mock.patch.object(quality, "find_tool", return_value="/usr/bin/doxygen") as find, (
            mock.patch.object(quality.os, "makedirs")
        ) as makedirs, mock.patch.object(quality, "run_cmd", return_value=0) as run:
            self.assertEqual(quality.cmd_docs([]), 0)
            find.assert_called_once_with("DOXYGEN", "doxygen")
            makedirs.assert_called_once_with(quality.ROOT / "build" / "docs", exist_ok=True)
            run.assert_called_once_with(["/usr/bin/doxygen", str(quality.ROOT / "docs" / "Doxyfile")])

    def test_cmd_docs_propagates_doxygen_exit_code(self) -> None:
        with mock.patch.object(quality, "find_tool", return_value="doxygen"), (
            mock.patch.object(quality.os, "makedirs")
        ), mock.patch.object(quality, "run_cmd", return_value=3):
            self.assertEqual(quality.cmd_docs([]), 3)

    def test_cmd_docs_missing_doxygen_fails_with_hint(self) -> None:
        with mock.patch.object(quality, "find_tool", return_value=None):
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                self.assertEqual(quality.cmd_docs([]), 1)
            self.assertIn("DOXYGEN", err.getvalue())

    def test_cmd_hygiene_flags_real_file(self) -> None:
        tmp = quality.ROOT / "tmp_quality_hygiene_probe.txt"
        try:
            tmp.write_text("bad trailing   \n", encoding="utf-8")
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(quality.cmd_hygiene([tmp.name]), 1)
            tmp.write_text("clean line\n", encoding="utf-8")
            self.assertEqual(quality.cmd_hygiene([tmp.name]), 0)
        finally:
            tmp.unlink(missing_ok=True)


if __name__ == "__main__":
    unittest.main()
