"""Check SDK source selection without a compiler, device or application resources."""
import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch


ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / "simulator/sdk"
sys.path.insert(0, str(ROOT / "tools"))
import faz_build


class ApplicationSourceTests(unittest.TestCase):
    def testBundledApplications(self):
        self.assertTrue((SDK / "include/faz_api.h").is_file())
        self.assertEqual(faz_build.resolveSource("paint"), SDK / "examples/paint/main.c")
        for name in ("asphalt4", "snakes", "ultramp3"):
            with self.subTest(application=name):
                self.assertEqual(faz_build.resolveSource(name), SDK / "apps" / name / "main.cpp")

    def testCustomSourceOverridesBundledDirectory(self):
        directory = SDK / "examples/paint"
        for name in ("custom-paint", "snakes"):
            with self.subTest(application=name):
                self.assertEqual(faz_build.resolveSource(name, directory), directory / "main.c")

    def testUnknownApplicationRequiresSource(self):
        with self.assertRaisesRegex(ValueError, "--source"):
            faz_build.resolveSource("custom-paint")

    def testUnsafeNamesRejectedEvenWithExplicitSource(self):
        invalidNames = ("", ".", "..", "../paint", "a/b", r"a\b", "C:paint", "paint.", "paint ")
        for name in invalidNames:
            with self.subTest(application=name):
                with self.assertRaisesRegex(ValueError, "Invalid application name"):
                    faz_build.resolveSource(name, SDK / "examples/paint")

    def testMissingDirectoryAndEntryPoint(self):
        with self.assertRaisesRegex(FileNotFoundError, "Application directory"):
            faz_build.resolveSource("custom", SDK / "include/faz_api.h")
        with self.assertRaisesRegex(FileNotFoundError, "main.cpp or main.c"):
            faz_build.resolveSource("custom", SDK / "include")

    def testMissingCompilerReportsConfigurationOption(self):
        with patch.dict(os.environ, {"FAZ_XTENSA_CXX": "", "LOCALAPPDATA": ""}):
            with self.assertRaisesRegex(FileNotFoundError, "FAZ_XTENSA_CXX"):
                faz_build.compiler()
        with patch.dict(os.environ, {"FAZ_XTENSA_CXX": str(SDK)}):
            with self.assertRaisesRegex(FileNotFoundError, "FAZ_XTENSA_CXX"):
                faz_build.compiler()


if __name__ == "__main__":
    unittest.main()
