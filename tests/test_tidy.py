"""Static-analysis runner tests; no installed analyzer or C toolchain needed."""

from contextlib import redirect_stderr, redirect_stdout
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("project_tidy", ROOT / "scripts/tidy.py")
assert SPEC and SPEC.loader
TIDY = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(TIDY)


class TidyTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="compiler-tidy-test-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.build = self.root / "build"
        self.build.mkdir()
        self.database = self.build / "compile_commands.json"
        self.sources = [self.root / "driver.c", self.root / "src/worker.c"]
        for source in self.sources:
            source.parent.mkdir(parents=True, exist_ok=True)
            source.write_text("int example(void) { return 0; }\n", encoding="utf-8")
        self.version = (ROOT / "requirements-tidy.txt").read_text().strip().split("==")[1]
        (self.root / "requirements-tidy.txt").write_text(f"clang-tidy=={self.version}\n")

        self.entries = [
            {"directory": str(self.root), "file": "driver.c",
             "arguments": ["clang", "-std=c11", "-c", "driver.c"]},
            {"directory": "src", "file": "worker.c",
             "command": "clang -std=c11 -c worker.c"},
        ]
        self.write_entries(self.entries)

    def write_entries(self, entries):
        self.database.write_text(json.dumps(entries), encoding="utf-8")

    def load_sources(self):
        return TIDY.load_sources(self.database, self.root)

    def test_relative_absolute_and_assembly_entries(self):
        self.entries[0]["file"] = str(self.sources[0])
        self.entries.append({"directory": str(self.root), "file": "src/runtime/runtime.S",
                             "arguments": ["clang", "-c", "src/runtime/runtime.S"]})
        self.write_entries(self.entries)
        self.assertEqual(self.load_sources(), self.sources)

    def test_new_source_without_database_entry_is_rejected(self):
        self.write_entries(self.entries[:1])
        with self.assertRaisesRegex(ValueError, "missing project C files:.*worker.c"):
            self.load_sources()

    def test_nested_new_module_is_discovered(self):
        source = self.root / "src/codegen/new.c"
        source.parent.mkdir(parents=True)
        source.write_text("int fresh(void) { return 0; }\n")
        with self.assertRaisesRegex(ValueError, "missing project C files:.*new.c"):
            self.load_sources()
        self.entries.append({"directory": str(self.root), "file": str(source),
                             "arguments": ["clang", "-c", str(source)]})
        self.write_entries(self.entries)
        self.assertEqual(set(self.load_sources()), set(self.sources + [source]))

    def test_generated_build_sources_are_excluded(self):
        (self.build / "generated.c").write_text("int scratch(void) { return 0; }\n")
        self.assertEqual(self.load_sources(), self.sources)

    def test_empty_source_tree_is_rejected(self):
        for source in self.sources:
            source.unlink()
        with self.assertRaisesRegex(ValueError, "no project C"):
            TIDY.load_sources(self.database, self.root)

    def test_malformed_database_is_rejected(self):
        for entries in ({}, [None], [{"file": "driver.c"}],
                        [{"directory": str(self.root), "file": "driver.c"}],
                        [{"directory": str(self.root), "file": "driver.c", "arguments": []}]):
            with self.subTest(entries=entries):
                self.write_entries(entries)
                with self.assertRaises(ValueError):
                    self.load_sources()

    def test_missing_database_is_rejected(self):
        self.database.unlink()
        with self.assertRaises(FileNotFoundError):
            self.load_sources()

    def test_pinned_release_matches_formatter(self):
        formatter_version = (ROOT / "requirements-format.txt").read_text().strip().split("==")[1]
        self.assertEqual(self.version, formatter_version)

    def test_pinned_version_is_accepted(self):
        result = SimpleNamespace(stdout=f"LLVM version {self.version}\n")
        with mock.patch.object(TIDY.subprocess, "run", return_value=result):
            TIDY.require_version("clang-tidy", self.root)

    def test_other_versions_are_rejected(self):
        for version in ("LLVM version 0.0.0", "unrecognized version output"):
            with self.subTest(version=version):
                with mock.patch.object(TIDY.subprocess, "run",
                                       return_value=SimpleNamespace(stdout=version)):
                    with self.assertRaisesRegex(ValueError, "is required"):
                        TIDY.require_version("clang-tidy", self.root)

    def run_main(self, results):
        with mock.patch.object(TIDY, "ROOT", self.root), \
             mock.patch.object(sys, "argv", ["tidy.py", "--build-dir", "build",
                                            "--clang-tidy", "chosen-clang-tidy"]), \
             mock.patch.object(TIDY, "load_sources", return_value=self.sources), \
             mock.patch.object(TIDY, "require_version"), \
             mock.patch.object(TIDY.subprocess, "run", side_effect=results) as run, \
             redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            code = TIDY.main()
        return code, run

    def test_success_checks_all_sources_using_database_arguments(self):
        code, run = self.run_main([SimpleNamespace(returncode=0)] * 2)
        self.assertEqual(code, 0)
        self.assertEqual(run.call_count, 2)
        for call, source in zip(run.call_args_list, self.sources):
            command = call.args[0]
            self.assertEqual(command[:3], ["chosen-clang-tidy", "-p", str(self.build)])
            self.assertIn("--config-file=" + str(self.root / ".clang-tidy"), command)
            self.assertIn("--warnings-as-errors=*", command)
            self.assertEqual(command[-1], str(source))
            self.assertEqual(call.kwargs["cwd"], self.root)
            self.assertGreater(call.kwargs["timeout"], 0)

    def test_diagnostic_failure_is_propagated_and_other_sources_still_checked(self):
        code, run = self.run_main([SimpleNamespace(returncode=1), SimpleNamespace(returncode=0)])
        self.assertEqual(code, 1)
        self.assertEqual(run.call_count, 2)

    def test_timeout_is_failure(self):
        code, _ = self.run_main(subprocess.TimeoutExpired("clang-tidy", 180))
        self.assertEqual(code, 1)


if __name__ == "__main__":
    unittest.main()
