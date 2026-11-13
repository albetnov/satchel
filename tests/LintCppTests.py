import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

RUNNER = Path(__file__).resolve().parents[1] / "cmake" / "LintCpp.py"


@unittest.skipIf(os.name == "nt" or not shutil.which("c++"), "Requires a Unix-style compiler")
class LintCppTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.src = self.root / "src"
        self.build = self.root / "build"
        self.tools = self.root / "tools"
        for directory in (self.src, self.build, self.tools):
            directory.mkdir()
        (self.root / ".clang-tidy").write_text("Checks: '*'\n")
        (self.src / "shared.h").write_text("#define VALUE 1\n")
        (self.src / "one.cpp").write_text('#include "shared.h"\nint one = VALUE;\n')
        (self.src / "two.cpp").write_text("int two = 2;\n")
        tidy = self.tools / "clang-tidy"
        tidy.write_text('#!/bin/sh\nif [ "$1" = "--version" ]; then echo mock-tidy; exit 0; fi\nexit 0\n')
        tidy.chmod(0o755)
        self.env = dict(os.environ, PATH=str(self.tools) + os.pathsep + os.environ["PATH"])
        compiler = shutil.which("c++")
        self.database = []
        for name in ("one.cpp", "two.cpp"):
            source = self.src / name
            output = self.build / "CMakeFiles" / "rdr2-mod-manager.dir" / (name + ".o")
            self.database.append({"directory": str(self.build), "file": str(source),
                                  "output": str(output),
                                  "arguments": [compiler, "-c", str(source), "-o", str(output)]})
        # A test target's entry must not cause a second analysis of the same source.
        self.database.append(dict(self.database[0], output=str(self.build / "tests" / "one.o")))
        self.write_database()

    def write_database(self):
        (self.build / "compile_commands.json").write_text(json.dumps(self.database))

    def run_lint(self, *extra):
        result = subprocess.run([sys.executable, str(RUNNER), "--source-dir", str(self.root),
                                 "--build-dir", str(self.build), *extra,
                                 "--sources", "src/one.cpp", "src/two.cpp"],
                                env=self.env, text=True, capture_output=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout

    def test_incremental_dependencies_and_full_run(self):
        first = self.run_lint()
        self.assertEqual(first.count("checked:"), 2)
        self.assertEqual(self.run_lint().count("cached:"), 2)
        (self.src / "shared.h").write_text("#define VALUE 3\n")
        changed = self.run_lint()
        self.assertIn("checked: src/one.cpp", changed)
        self.assertIn("cached: src/two.cpp", changed)
        (self.root / ".clang-tidy").write_text("Checks: '-*'\n")
        self.assertEqual(self.run_lint().count("checked:"), 2)
        self.assertEqual(self.run_lint("--full").count("checked:"), 2)
        self.database[1]["arguments"].insert(1, "-DNEW_FLAG")
        self.write_database()
        changed = self.run_lint()
        self.assertIn("cached: src/one.cpp", changed)
        self.assertIn("checked: src/two.cpp", changed)

    def test_failed_lint_is_not_cached(self):
        tidy = self.tools / "clang-tidy"
        tidy.write_text('#!/bin/sh\nif [ "$1" = "--version" ]; then echo mock-tidy; exit 0; fi\nexit 1\n')
        for _ in range(2):
            result = subprocess.run([sys.executable, str(RUNNER), "--source-dir", str(self.root),
                                     "--build-dir", str(self.build), "--sources", "src/one.cpp"],
                                    env=self.env, text=True, capture_output=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("FAILED: src/one.cpp", result.stdout)

    def test_new_optional_header_invalidates_cache(self):
        (self.src / "one.cpp").write_text(
            '#if __has_include("optional.h")\n#include "optional.h"\n#endif\nint one;\n')
        self.run_lint()
        self.assertEqual(self.run_lint().count("cached:"), 2)
        (self.src / "optional.h").write_text("#define OPTION 1\n")
        changed = self.run_lint()
        self.assertIn("checked: src/one.cpp", changed)
        self.assertIn("cached: src/two.cpp", changed)


if __name__ == "__main__":
    unittest.main()
