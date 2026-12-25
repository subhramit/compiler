"""Build the C compiler implementation and assemble its handwritten runtime."""

import argparse
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent


def resolve_tool(value):
    path = Path(value).expanduser()
    if path.is_file():
        return str(path.resolve())
    if (ROOT / path).is_file():
        return str((ROOT / path).resolve())
    return shutil.which(value)


def find_tool(explicit=None):
    if explicit or os.environ.get("CC"):
        value = explicit or os.environ["CC"]
        found = resolve_tool(value)
        if not found:
            raise RuntimeError(f"C compiler not found: {value!r} (use one executable path)")
        return found
    for candidate in ("build/toolchain/ziglang/zig.exe", "build/toolchain/ziglang/zig",
                      "cc", "gcc", "clang", "zig"):
        found = resolve_tool(candidate)
        if found:
            return found
    raise RuntimeError("No C compiler found. Install GCC/Clang, or run:\n"
                       "  python -m pip install --target build/toolchain ziglang")


def c_string(value):
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def load_compile_commands(fragments, sources, directory):
    """Validate native Clang -MJ records without rewriting their arguments."""
    expected = {source.resolve() for source in sources}
    seen = set()
    records = []
    for fragment in fragments:
        try:
            text = fragment.read_text(encoding="utf-8").strip()
            # -MJ writes one JSON object followed by a comma, not a JSON array.
            if text.endswith(","):
                text = text[:-1]
            record = json.loads(text)
        except (OSError, ValueError) as error:
            raise RuntimeError(
                f"Invalid or missing native -MJ record {fragment}: {error}. "
                "--compile-commands requires a compiler supporting Clang's native -MJ output; "
                "use --cc clang-18."
            ) from error
        if not isinstance(record, dict):
            raise RuntimeError(f"Invalid native -MJ record {fragment}: expected an object")
        working = record.get("directory")
        source = record.get("file")
        arguments = record.get("arguments")
        if (not isinstance(working, str) or not working or
                not Path(working).is_absolute() or
                Path(working).resolve() != directory.resolve()):
            raise RuntimeError(f"Invalid native -MJ directory in {fragment}: {working!r}")
        if not isinstance(source, str) or not source:
            raise RuntimeError(f"Invalid native -MJ source in {fragment}: {source!r}")
        resolved = (Path(working) / source).resolve()
        if resolved not in expected or not resolved.is_file():
            raise RuntimeError(f"Unexpected native -MJ source in {fragment}: {source!r}")
        if resolved in seen:
            raise RuntimeError(f"Duplicate native -MJ source: {resolved}")
        if (not isinstance(arguments, list) or not arguments or
                not all(isinstance(arg, str) for arg in arguments) or not arguments[0]):
            raise RuntimeError(f"Invalid native -MJ arguments in {fragment}")
        if "-cc1" in arguments or "-cc1as" in arguments:
            raise RuntimeError(f"Expected driver-level native -MJ arguments in {fragment}, "
                               "not internal frontend arguments")
        seen.add(resolved)
        records.append(record)
    if not expected or seen != expected:
        missing = ", ".join(str(source) for source in sorted(expected - seen))
        raise RuntimeError(f"Incomplete native -MJ source coverage; missing: {missing}")
    return records


def build_with_compile_commands(tool_command, flags, ldflags, sources, output):
    objects_dir = output.parent / (output.name + ".objects")
    objects_dir.mkdir(parents=True, exist_ok=True)
    # Fresh fragments ensure a compiler ignoring -MJ cannot reuse old records.
    with tempfile.TemporaryDirectory(prefix=".compile-commands-", dir=output.parent) as temporary:
        staging = Path(temporary)
        objects = []
        fragments = []
        for index, source in enumerate(sources):
            obj = objects_dir / f"{index}-{source.stem}.o"
            fragment = staging / f"{index}.json"
            command = tool_command + flags + [
                "-c", str(source), "-o", str(obj), "-MJ", str(fragment)]
            try:
                subprocess.run(command, check=True, timeout=180, cwd=ROOT)
            except subprocess.CalledProcessError as error:
                raise RuntimeError(
                    f"Compilation failed for {source}: {error}. "
                    "--compile-commands requires native Clang -MJ support "
                    "(use --cc clang-18)."
                ) from error
            objects.append(str(obj))
            fragments.append(fragment)
        records = load_compile_commands(fragments, sources, ROOT)
        subprocess.run(tool_command + flags + objects + ldflags + ["-lm", "-o", str(output)],
                       check=True, timeout=180, cwd=ROOT)
        database = staging / "compile_commands.json"
        database.write_text(json.dumps(records, indent=2) + "\n", encoding="utf-8")
        database.replace(output.parent / "compile_commands.json")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", help="GCC/Clang/Zig executable path (not a shell command)")
    parser.add_argument("--output", type=Path, help="output executable path")
    parser.add_argument("--compile-commands", action="store_true",
                        help="write compile_commands.json beside the output using native Clang -MJ")
    args = parser.parse_args()
    try:
        output = (args.output or ROOT / "build" / ("compiler.exe" if os.name == "nt" else "compiler")).resolve()
        if args.compile_commands:
            # Invalidate before tool discovery or any build step can fail.
            (output.parent / "compile_commands.json").unlink(missing_ok=True)
        tool = find_tool(args.cc)
        output.parent.mkdir(parents=True, exist_ok=True)
        runtime = output.parent / "runtime.o"
        tool_command = [tool]
        if Path(tool).stem.lower() == "zig":
            tool_command.append("cc")
        subprocess.run(tool_command + ["-c", "-x", "assembler-with-cpp",
                       str(ROOT / "src/runtime/runtime.S"), "-o", str(runtime)],
                       check=True, timeout=120, cwd=ROOT)
        sources = [ROOT / "driver.c", *sorted((ROOT / "src").rglob("*.c"))]
        flags = shlex.split(os.environ.get("CFLAGS", "-std=c11 -O2 -Wall -Wextra"))
        flags += ["-DCOMPILER_ROOT=" + c_string(ROOT.as_posix()),
                  "-DDEFAULT_CC=" + c_string(Path(tool).as_posix()),
                  "-DDEFAULT_RUNTIME=" + c_string(runtime.as_posix())]
        ldflags = shlex.split(os.environ.get("LDFLAGS", ""))
        if args.compile_commands:
            build_with_compile_commands(tool_command, flags, ldflags, sources, output)
        else:
            command = tool_command + flags + [*(str(source) for source in sources),
                                              *ldflags, "-lm", "-o", str(output)]
            subprocess.run(command, check=True, timeout=180, cwd=ROOT)
        print(f"Built {output}\nAssembly runtime: {runtime}\nAssembler/linker driver: {tool}")
        if args.compile_commands:
            print(f"Compilation database: {output.parent / 'compile_commands.json'}")
        return 0
    except (RuntimeError, OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"Build failed: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
