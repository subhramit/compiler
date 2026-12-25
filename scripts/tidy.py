"""Analyze project C translation units using a captured compilation database."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def load_sources(database, root):
    entries = json.loads(database.read_text(encoding="utf-8"))
    if not isinstance(entries, list):
        raise ValueError("compile_commands.json must contain a list of compilation commands")
    compiled = set()
    for entry in entries:
        if not isinstance(entry, dict) or not all(
            isinstance(entry.get(key), str) for key in ("directory", "file")
        ):
            raise ValueError("each compilation command must specify a directory and file")
        arguments = entry.get("arguments")
        command = entry.get("command")
        valid_arguments = (
            isinstance(arguments, list) and arguments
            and all(isinstance(argument, str) for argument in arguments)
        )
        valid_command = isinstance(command, str) and command.strip()
        if not (valid_arguments or valid_command):
            raise ValueError("each compilation command must contain arguments or a command")
        directory = Path(entry["directory"])
        if not directory.is_absolute():
            directory = root / directory
        compiled.add((directory / entry["file"]).resolve())
    sources = ([root / "driver.c"] if (root / "driver.c").is_file() else [])
    sources += sorted(path for path in (root / "src").rglob("*.c") if path.is_file())
    sources = [source.resolve() for source in sources]
    if not sources:
        raise ValueError("no project C translation units found")
    missing = [str(source.relative_to(root)) for source in sources if source not in compiled]
    if missing:
        raise ValueError("compilation database is missing project C files: " + ", ".join(missing))
    return sources


def require_version(executable, root):
    requirement = (root / "requirements-tidy.txt").read_text(encoding="utf-8").strip()
    if not requirement.startswith("clang-tidy=="):
        raise ValueError("requirements-tidy.txt must pin a clang-tidy version")
    expected = requirement.removeprefix("clang-tidy==")
    result = subprocess.run(
        [executable, "--version"], cwd=root, capture_output=True, text=True,
        check=True, timeout=15
    )
    version = re.search(r"\bversion\s+(\d+\.\d+\.\d+)\b", result.stdout)
    if not version or version.group(1) != expected:
        raise ValueError(f"clang-tidy {expected} is required; found: {result.stdout.strip()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build",
                        help="directory containing compile_commands.json (default: build)")
    parser.add_argument("--clang-tidy", default="clang-tidy", help="clang-tidy executable path")
    args = parser.parse_args()
    directory = args.build_dir.expanduser()
    if not directory.is_absolute():
        directory = ROOT / directory
    directory = directory.resolve()
    try:
        sources = load_sources(directory / "compile_commands.json", ROOT)
        require_version(args.clang_tidy, ROOT)
        failed = False
        for source in sources:
            print(f"Analyzing {source.relative_to(ROOT)}", flush=True)
            result = subprocess.run(
                [args.clang_tidy, "-p", str(directory),
                 "--config-file=" + str(ROOT / ".clang-tidy"),
                 "--warnings-as-errors=*", "--quiet", str(source)],
                cwd=ROOT, timeout=180
            )
            if result.returncode:
                failed = True
        if failed:
            print("Static analysis failed; fix the diagnostics above.", file=sys.stderr)
            return 1
        print(f"Static analysis passed for {len(sources)} C translation units.")
        return 0
    except (OSError, UnicodeError, ValueError, subprocess.SubprocessError) as error:
        print(f"Static analysis failed: {error}", file=sys.stderr)
        print("Install: python -m pip install -r requirements-tidy.txt", file=sys.stderr)
        print("Generate the database with: python build.py --cc clang-18 --compile-commands", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
