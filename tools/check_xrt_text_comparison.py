"""Check borrowed string comparisons, call arguments, cleanup and debug ownership."""

import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


FIXTURES = Path(__file__).resolve().parents[1] / "test" / "xrt"


def check_literals(source):
    # Match the actual bytes, including the interior NUL and the C terminator.
    values = Counter()
    for block in re.findall(r"static const unsigned char text_literal_\d+\[\]\s*=\s*\{([^}]*)\}", source):
        values[bytes(int(v, 16) for v in re.findall(r"0x([0-9a-fA-F]{2})", block))] += 1
    for literal, minimum in (("协\0议", 1), ("demo.v2", 3), ("answer", 1), ("", 2)):
        if values[literal.encode() + b"\0"] < minimum:
            raise ValueError(f"missing borrowed comparison literal {literal!r}")
    # Each occurs as both a comparison operand and a read-only call argument.
    for literal in ("test/topic", "数\0据", "first"):
        if values[literal.encode() + b"\0"] < 2:
            raise ValueError(f"missing borrowed argument {literal!r}")
    for literal in ("owned", "closure", "rewritten", "captured"):
        if values[literal.encode() + b"\0"]:
            raise ValueError(f"borrowed an ineligible literal {literal!r}")
    return sum(values.values())


def check(xl):
    xl = xl.resolve(strict=True)
    parent = Path(tempfile.gettempdir()).resolve()
    with tempfile.TemporaryDirectory(prefix="xrt-text-", dir=parent) as directory:
        root = Path(directory).resolve()
        if root.parent != parent or not root.name.startswith("xrt-text-"):
            raise ValueError("unexpected scratch path")
        env = dict(os.environ, TEMP=directory, TMP=directory, TMPDIR=directory)
        for key in ("XLANG_SDK_ROOT", "XLANG_PACKAGE_PATH"):
            env.pop(key, None)
        for name in ("text_comparison.xl", "paired_sample.xl"):
            shutil.copyfile(FIXTURES / name, root / name)

        def run(*args):
            result = subprocess.run(args, cwd=root, env=env, capture_output=True, timeout=180)
            if result.returncode:
                detail = (result.stdout + result.stderr).decode("utf-8", "replace")
                raise RuntimeError(f"{args} exited {result.returncode}\n{detail}")
            return result.stdout.strip()

        case = root / "text_comparison.xl"
        c = root / "generated.c"
        run(xl, "cgen", case, "--emit", c, "--emit-header", root / "generated.h")
        report = {"literals": check_literals(c.read_text(encoding="utf-8"))}
        for variant, flags in (("normal", []), ("debug", ["--debug"])):
            exe = root / (variant + (".exe" if os.name == "nt" else ""))
            jit = run(xl, "run", case, *flags)
            run(xl, "build", case, *flags, "-o", exe)
            standalone = run(exe)
            lines = jit.splitlines()
            if (lines != standalone.splitlines() or len(lines) != 4
                    or not all(re.fullmatch(rb"\d+ 0", line) for line in lines)):
                raise ValueError(f"{variant} JIT {jit!r}, standalone {standalone!r}")
            for suffix, line in zip(("", "Reads", "Selection", "Arguments"), lines):
                report[variant + suffix] = int(line.split()[0])
        # Each ordinary comparison borrows both inputs, including either
        # branch of a coalesced input. Debug retains two owning temporaries.
        # Each debug call also keeps two arguments and four comparison inputs.
        keys = ("", "Reads", "Selection", "Arguments")
        if (any(report["normal" + key] for key in keys)
                or [report["debug" + key] for key in keys] != [192, 256, 256, 192]):
            raise ValueError(f"unexpected XRT allocations {report}")
        return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    print(json.dumps(check(parser.parse_args().xl)))
