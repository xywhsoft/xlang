"""Generate the SDK product version before compiling or embedding the header."""
import argparse
import json
from pathlib import Path
import re


def header(version: str) -> str:
    if not re.fullmatch(r"(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}", version):
        raise ValueError("Expected major.minor.patch in displayVersion")
    major, minor, patch = map(int, version.split("."))
    if major > 65535 or minor > 255 or patch > 255:
        raise ValueError("Product version exceeds the 16/8/8 bit version code")
    code = (major << 16) | (minor << 8) | patch
    return f"""#ifndef XL_VERSION_H
#define XL_VERSION_H

/* Product release identity; independent of the C context/options ABI version. */
#define XL_VERSION_MAJOR {major}
#define XL_VERSION_MINOR {minor}
#define XL_VERSION_PATCH {patch}
#define XL_VERSION_TEXT "{version}"
#define XL_VERSION_CODE 0x{code:08x}u

#endif
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    metadata = json.loads((root / "ide/data/version.json").read_text(encoding="utf-8"))
    text = header(metadata["displayVersion"])
    old = args.output.read_bytes() if args.output.is_file() else b""
    data = text.replace("\n", "\r\n" if b"\r\n" in old else "\n").encode("ascii")
    if old != data:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(data)


if __name__ == "__main__":
    main()
