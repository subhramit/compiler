"""Check or format project C sources and headers."""

import argparse
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--check", action="store_true", help="fail if formatting changes are needed")
    mode.add_argument("--fix", action="store_true", help="format files in place")
    parser.add_argument("--clang-format", default="clang-format", help="clang-format executable path")
    args = parser.parse_args()
    try:
        files = ([ROOT / "driver.c"] if (ROOT / "driver.c").is_file() else [])
        files += sorted(path for path in (ROOT / "src").rglob("*")
                        if path.is_file() and path.suffix in (".c", ".h"))
        if not files:
            print("No project C files to format.")
            return 0
        command = [args.clang_format, "--style=file"]
        command += ["--dry-run", "--Werror"] if args.check else ["-i"]
        subprocess.run(command + [str(path) for path in files], cwd=ROOT, check=True, timeout=60)
        print(f"{'Checked' if args.check else 'Formatted'} {len(files)} C files.")
        return 0
    except (OSError, UnicodeError, subprocess.SubprocessError) as error:
        print(f"Formatting failed: {error}", file=sys.stderr)
        print("Install the formatter with: python -m pip install -r requirements-format.txt", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
