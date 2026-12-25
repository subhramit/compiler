"""Build-driver regressions; native -MJ output is mocked, no C compiler needed."""

from contextlib import redirect_stderr, redirect_stdout
import importlib.util
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("project_build", ROOT / "build.py")
assert SPEC and SPEC.loader
BUILD = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(BUILD)


class BuildTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="compiler build test ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.output = self.root / "build" / ("compiler.exe" if os.name == "nt" else "compiler")
        self.output.parent.mkdir()
        self.database = self.output.parent / "compile_commands.json"
        self.tool = str(self.root / "tool chain" / "clang-18.exe")
        self.sources = [self.root / name for name in (
            "driver.c", "src/first/worker.c", "src/second/worker.c", "src/new/module.c")]
        for source in self.sources:
            source.parent.mkdir(parents=True, exist_ok=True)
            source.write_text("int example(void);\n", encoding="utf-8")
        self.sources = [self.sources[0], *sorted(self.sources[1:])]
        self.emitted = []

    def record(self, source):
        return {"directory": str(self.root),
                "file": str(source.relative_to(self.root)),
                "arguments": [self.tool, "-xc", "-std=c11", "-fPIC", "-c", str(source)]}

    def fragment(self, name, record, trailing_comma=True):
        fragment = self.root / name
        fragment.write_text(json.dumps(record) + (",\n  " if trailing_comma else "\n"),
                            encoding="utf-8")
        return fragment

    def native_run(self, command, **kwargs):
        if "-MJ" in command:
            source = Path(command[command.index("-c") + 1])
            record = self.record(source)
            # The compiler, not build.py, is responsible for these native arguments.
            record["arguments"] = command[:-2] + ["--target=x86_64-native-test"]
            record["output"] = command[command.index("-o") + 1]
            self.emitted.append(record)
            Path(command[command.index("-MJ") + 1]).write_text(
                json.dumps(record) + ",\n", encoding="utf-8")
        return subprocess.CompletedProcess(command, 0)

    def run_main(self, *, compile_commands=True, extra_args=(), env=None,
                 run_effect=None, tool_error=None):
        argv = ["build.py", "--cc", self.tool]
        if compile_commands:
            argv.append("--compile-commands")
        stdout, stderr = io.StringIO(), io.StringIO()
        with mock.patch.object(BUILD, "ROOT", self.root), \
             mock.patch.object(sys, "argv", argv + list(extra_args)), \
             mock.patch.dict(os.environ, env or {}, clear=True), \
             mock.patch.object(BUILD, "find_tool", return_value=self.tool,
                               side_effect=tool_error) as find, \
             mock.patch.object(BUILD.subprocess, "run",
                               side_effect=run_effect or self.native_run) as run, \
             redirect_stdout(stdout), redirect_stderr(stderr):
            code = BUILD.main()
        return code, run, find, stdout.getvalue(), stderr.getvalue()

    def test_aggregate_native_trailing_commas_and_preserve_records(self):
        records = [self.record(source) for source in self.sources]
        records[0]["arguments"] += ["-DVALUE=two words", "-Xclang", "-pic-level", "-Xclang", "2"]
        records[0]["arguments"] += ["-D", 'COMPILER_ROOT="path with spaces"']
        records[0]["output"] = "native-object.o"
        fragments = [self.fragment(f"{index}.json", record, index != 0)
                     for index, record in enumerate(records)]
        result = BUILD.load_compile_commands(fragments, self.sources, self.root)
        self.assertEqual(result, records)

    def test_absolute_sources_are_accepted(self):
        record = self.record(self.sources[0])
        record["file"] = str(self.sources[0])
        result = BUILD.load_compile_commands(
            [self.fragment("absolute.json", record)], self.sources[:1], self.root)
        self.assertEqual(result, [record])

    def test_missing_and_malformed_fragments_are_rejected(self):
        fragment = self.root / "broken.json"
        with self.assertRaisesRegex(RuntimeError, "native -MJ.*clang-18"):
            BUILD.load_compile_commands([fragment], self.sources, self.root)
        for text in ("", "not JSON", "{},{}", "[]", "null"):
            with self.subTest(text=text):
                fragment.write_text(text, encoding="utf-8")
                with self.assertRaises(RuntimeError):
                    BUILD.load_compile_commands([fragment], self.sources, self.root)

    def test_invalid_record_fields_are_rejected(self):
        cases = [("directory", value) for value in (None, "", 42, ".", str(self.root / "src"))]
        cases += [("file", value) for value in (None, "", 42, "outside.c")]
        cases += [("arguments", value) for value in (None, "clang -c driver.c", [], [""], ["clang", 42])]
        for field, value in cases:
            with self.subTest(field=field, value=value):
                record = self.record(self.sources[0])
                record[field] = value
                fragment = self.fragment("invalid.json", record)
                with self.assertRaises(RuntimeError):
                    BUILD.load_compile_commands([fragment], self.sources[:1], self.root)

    def test_internal_frontend_commands_are_rejected(self):
        record = self.record(self.sources[0])
        record["arguments"] = [self.tool, "-cc1", "-mrelocation-model", "pic",
                               str(self.sources[0])]
        fragment = self.fragment("frontend.json", record)
        with self.assertRaisesRegex(RuntimeError, "driver-level.*internal frontend"):
            BUILD.load_compile_commands([fragment], self.sources[:1], self.root)

    def test_duplicate_and_incomplete_source_coverage_are_rejected(self):
        fragment = self.fragment("one.json", self.record(self.sources[0]))
        with self.assertRaisesRegex(RuntimeError, "Duplicate"):
            BUILD.load_compile_commands([fragment, fragment], self.sources, self.root)
        with self.assertRaisesRegex(RuntimeError, "coverage; missing:"):
            BUILD.load_compile_commands([fragment], self.sources, self.root)
        with self.assertRaisesRegex(RuntimeError, "coverage"):
            BUILD.load_compile_commands([], [], self.root)

    def test_deleted_source_is_rejected(self):
        fragment = self.fragment("deleted.json", self.record(self.sources[0]))
        self.sources[0].unlink()
        with self.assertRaisesRegex(RuntimeError, "Unexpected.*source"):
            BUILD.load_compile_commands([fragment], self.sources[:1], self.root)

    def test_opt_in_compiles_each_discovered_source_then_links_objects(self):
        (self.output.parent / "generated.c").write_text("not a project source")
        code, run, find, _, stderr = self.run_main()
        self.assertEqual((code, stderr), (0, ""))
        find.assert_called_once_with(self.tool)
        commands = [call.args[0] for call in run.call_args_list]
        self.assertEqual(len(commands), len(self.sources) + 2)
        runtime = self.output.parent / "runtime.o"
        self.assertEqual(commands[0], [self.tool, "-c", "-x", "assembler-with-cpp",
                                      str(self.root / "src/runtime/runtime.S"), "-o", str(runtime)])
        objects = []
        for command, source in zip(commands[1:-1], self.sources):
            self.assertEqual(command[command.index("-c") + 1], str(source))
            self.assertIn("-std=c11", command)
            self.assertIn("-DCOMPILER_ROOT=" + BUILD.c_string(self.root.as_posix()), command)
            self.assertIn("-DDEFAULT_CC=" + BUILD.c_string(Path(self.tool).as_posix()), command)
            self.assertIn("-DDEFAULT_RUNTIME=" + BUILD.c_string(runtime.as_posix()), command)
            self.assertIn("-MJ", command)
            objects.append(command[command.index("-o") + 1])
        self.assertEqual(len(set(objects)), len(self.sources))
        link = commands[-1]
        self.assertEqual(link[-3:], ["-lm", "-o", str(self.output)])
        self.assertNotIn("-MJ", link)
        self.assertNotIn("-c", link)
        self.assertNotIn(str(runtime), link)  # Prepared for the CLI, not linked into it.
        for source, obj in zip(self.sources, objects):
            self.assertNotIn(str(source), link)
            self.assertIn(obj, link)
        self.assertEqual(json.loads(self.database.read_text(encoding="utf-8")), self.emitted)
        for call in run.call_args_list:
            self.assertEqual(call.kwargs["cwd"], self.root)
            self.assertTrue(call.kwargs["check"])
            self.assertGreater(call.kwargs["timeout"], 0)
        self.assertFalse(list(self.output.parent.glob(".compile-commands-*")))

    def test_environment_flags_survive_compile_and_link_without_rewriting(self):
        cflags = ["-std=c11", "-O0", "-fPIC", "-DNOTE=two words", "-Xclang", "-fno-spell-checking"]
        env = {"CFLAGS": '-std=c11 -O0 -fPIC "-DNOTE=two words" -Xclang -fno-spell-checking',
               "LDFLAGS": '-Wl,--as-needed -L"library dir" -lexample'}
        code, run, _, _, stderr = self.run_main(env=env)
        self.assertEqual((code, stderr), (0, ""))
        for call in run.call_args_list[1:]:
            command = call.args[0]
            self.assertEqual(command[1:1 + len(cflags)], cflags)
            self.assertNotIn("-O2", command)
        for call in run.call_args_list[1:-1]:
            self.assertNotIn("-lexample", call.args[0])
        self.assertEqual(run.call_args_list[-1].args[0][-6:],
                         ["-Wl,--as-needed", "-Llibrary dir", "-lexample", "-lm", "-o", str(self.output)])
        self.assertEqual(json.loads(self.database.read_text(encoding="utf-8")), self.emitted)

    def test_default_zig_path_keeps_single_compile_link_and_no_database(self):
        self.tool = str(self.root / "zig.exe")
        code, run, _, _, stderr = self.run_main(compile_commands=False)
        self.assertEqual((code, stderr), (0, ""))
        self.assertEqual(run.call_count, 2)
        for call in run.call_args_list:
            self.assertEqual(call.args[0][:2], [self.tool, "cc"])
            self.assertNotIn("-MJ", call.args[0])
        for source in self.sources:
            self.assertIn(str(source), run.call_args_list[-1].args[0])
        self.assertFalse(self.database.exists())
        self.assertFalse((self.output.parent / (self.output.name + ".objects")).exists())

    def test_default_build_honors_environment_flags(self):
        code, run, _, _, stderr = self.run_main(
            compile_commands=False, env={"CFLAGS": "-std=c11 -g -fPIC", "LDFLAGS": "-pthread"})
        self.assertEqual((code, stderr), (0, ""))
        command = run.call_args_list[-1].args[0]
        self.assertEqual(command[1:4], ["-std=c11", "-g", "-fPIC"])
        self.assertEqual(command[-4:], ["-pthread", "-lm", "-o", str(self.output)])

    def test_custom_output_controls_runtime_objects_and_database_location(self):
        self.output = self.root / "custom output" / "my compiler"
        self.database = self.output.parent / "compile_commands.json"
        code, run, _, _, stderr = self.run_main(extra_args=["--output", str(self.output)])
        self.assertEqual((code, stderr), (0, ""))
        self.assertTrue(self.database.is_file())
        self.assertEqual(run.call_args_list[0].args[0][-1], str(self.output.parent / "runtime.o"))
        self.assertEqual(run.call_args_list[-1].args[0][-1], str(self.output))
        self.assertFalse((self.root / "build/compile_commands.json").exists())
        for record in self.emitted:
            self.assertEqual(Path(record["output"]).parent,
                             self.output.parent / (self.output.name + ".objects"))

    def test_missing_record_cannot_reuse_stale_fragments_or_database(self):
        self.database.write_text('[{"stale": true}]')
        stale = self.output.parent / (self.output.name + ".objects")
        stale.mkdir()
        (stale / "0.json").write_text(json.dumps(self.record(self.sources[0])) + ",")

        def omit_last(command, **kwargs):
            if "-MJ" in command and str(self.sources[-1]) in command:
                return subprocess.CompletedProcess(command, 0)
            return self.native_run(command, **kwargs)

        code, run, _, _, stderr = self.run_main(run_effect=omit_last)
        self.assertEqual(code, 1)
        self.assertIn("native -MJ", stderr)
        self.assertIn("--cc clang-18", stderr)
        self.assertFalse(self.database.exists())
        self.assertEqual(run.call_count, len(self.sources) + 1)  # No link.

    def test_unsupported_compiler_failure_is_actionable(self):
        self.database.write_text("stale")

        def unsupported(command, **kwargs):
            if "-MJ" in command:
                raise subprocess.CalledProcessError(1, command)
            return self.native_run(command, **kwargs)

        code, _, _, _, stderr = self.run_main(run_effect=unsupported)
        self.assertEqual(code, 1)
        self.assertIn("requires native Clang -MJ support", stderr)
        self.assertIn("--cc clang-18", stderr)
        self.assertFalse(self.database.exists())

    def test_invalid_native_record_prevents_link_and_publication(self):
        self.database.write_text("stale")

        def malformed(command, **kwargs):
            result = self.native_run(command, **kwargs)
            if "-MJ" in command:
                Path(command[command.index("-MJ") + 1]).write_text("invalid")
            return result

        code, run, _, _, stderr = self.run_main(run_effect=malformed)
        self.assertEqual(code, 1)
        self.assertIn("Invalid or missing native -MJ record", stderr)
        self.assertEqual(run.call_count, len(self.sources) + 1)
        self.assertFalse(self.database.exists())

    def test_all_build_failure_stages_invalidate_old_database(self):
        for stage in ("runtime", "compile", "link"):
            for kind in ("exit", "timeout", "oserror"):
                with self.subTest(stage=stage, kind=kind):
                    self.database.write_text("stale")

                    def fail(command, **kwargs):
                        # No database is visible while a build is in progress.
                        self.assertFalse(self.database.exists())
                        current = ("runtime" if "assembler-with-cpp" in command else
                                   "compile" if "-MJ" in command else "link")
                        if current == stage:
                            if kind == "exit":
                                raise subprocess.CalledProcessError(1, command)
                            if kind == "timeout":
                                raise subprocess.TimeoutExpired(command, 180)
                            raise OSError("mock tool failure")
                        return self.native_run(command, **kwargs)

                    code, _, _, _, stderr = self.run_main(run_effect=fail)
                    self.assertEqual(code, 1)
                    self.assertIn("Build failed:", stderr)
                    self.assertFalse(self.database.exists())
                    self.assertFalse(list(self.output.parent.glob(".compile-commands-*")))

    def test_missing_compiler_invalidates_old_database(self):
        self.database.write_text("stale")
        code, run, _, _, stderr = self.run_main(tool_error=RuntimeError("C compiler not found"))
        self.assertEqual(code, 1)
        self.assertIn("C compiler not found", stderr)
        run.assert_not_called()
        self.assertFalse(self.database.exists())

    def test_malformed_environment_flags_fail_cleanly(self):
        for name in ("CFLAGS", "LDFLAGS"):
            with self.subTest(name=name):
                self.database.write_text("stale")
                code, _, _, _, stderr = self.run_main(env={name: '"unterminated'})
                self.assertEqual(code, 1)
                self.assertIn("Build failed:", stderr)
                self.assertFalse(self.database.exists())

    def test_success_replaces_old_database_only_after_link(self):
        self.database.write_text("stale")

        def check_unpublished(command, **kwargs):
            self.assertFalse(self.database.exists())
            return self.native_run(command, **kwargs)

        code, _, _, _, stderr = self.run_main(run_effect=check_unpublished)
        self.assertEqual((code, stderr), (0, ""))
        self.assertEqual(json.loads(self.database.read_text(encoding="utf-8")), self.emitted)


if __name__ == "__main__":
    unittest.main()
