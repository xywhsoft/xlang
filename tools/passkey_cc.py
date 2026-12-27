"""Run MinGW GCC for cgo and normalize MinGW bigobj to standard x64 COFF."""
from pathlib import Path
import subprocess
import sys


def main(args):
    result = subprocess.run(["gcc", *args])
    if result.returncode or "-c" not in args:
        return result.returncode
    if "-o" in args:
        output = Path(args[args.index("-o") + 1])
    else:
        output = Path(next((arg[2:] for arg in args if arg.startswith("-o")), ""))
    if output.suffix.lower() != ".o" or not output.is_file():
        return 0
    with output.open("rb") as file:
        header = file.read(8)
    if header == bytes.fromhex("0000ffff02006486"):
        return subprocess.run(["objcopy", "-O", "pe-x86-64", output]).returncode
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
