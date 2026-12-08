"""Stage the standard-library reference and give the runtime README an entry."""

import argparse
from pathlib import Path
import shutil


def stage(root: Path, runtime: Path) -> None:
    relative = Path("docs/stdlib-function-reference.md")
    reference = runtime / relative
    reference.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(root / relative, reference)

    readme = runtime / "README.md"
    link = "- [标准库函数与常量参考](docs/stdlib-function-reference.md)"
    if not readme.is_file():
        readme.write_text("# xlang\n\n" + link + "\n", encoding="utf-8")
        return

    data = readme.read_bytes()
    if relative.as_posix().encode() in data:
        return
    newline = b"\r\n" if b"\r\n" in data else b"\n"
    lines = data.splitlines(keepends=True)
    bullet = next((i for i, line in enumerate(lines) if b"](examples/README.md)" in line), None)
    if bullet is None:
        ending = b"" if not data or data.endswith(newline) else newline
        data += ending + newline + link.encode() + newline
    else:
        if not lines[bullet].endswith(newline):
            lines[bullet] += newline
        lines.insert(bullet + 1, link.encode() + newline)
        data = b"".join(lines)
    readme.write_bytes(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("runtime", type=Path)
    args = parser.parse_args()
    stage(args.root, args.runtime)
