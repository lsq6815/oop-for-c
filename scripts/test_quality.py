"""Unit tests for scripts/quality.py helpers."""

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


if __name__ == "__main__":
    unittest.main()
