"""Check the installed XRT replacements and their legacy protocol contracts."""

import argparse
import json
from pathlib import Path
from tempfile import TemporaryDirectory

from check_xrt_companions import check, execute, verify_inputs


CASES = {
    "xmqtt": ("codec", "allocations", "stream", "abort"),
    "xredis": ("contract", "allocations", "commands"),
}


def verify_packages(runtime):
    for directory in (runtime / "extlibs", runtime / "toolchains/packages/common"):
        if directory != runtime / "extlibs" and not directory.exists():
            continue
        for name in CASES:
            retired = directory / name[1:]
            if retired.exists():
                raise ValueError(f"Retired package still installed: {retired}")
            manifest = directory / name / "xlang.package.json"
            if json.loads(manifest.read_bytes())["name"] != name:
                raise ValueError(f"Unexpected package name in {manifest}")


def verify(root, out, timeout):
    runtime = root / "release/win_x64"
    xl = runtime / "xl.exe"
    verify_packages(runtime)
    check(xl, out / "examples", timeout)
    for name, cases in CASES.items():
        package = runtime / "extlibs" / name
        tests = root / "lib/bindings" / name / "test"
        sources = [root / "test/cases" / f"extlib_{name}.xl"]
        sources.extend(tests / f"compat_{case}.xl" for case in cases)
        for source in sources:
            with TemporaryDirectory(dir=out, prefix="case-") as folder:
                work = Path(folder).resolve()
                key = f"{name}-{source.stem}"
                image = work / (key + ".exe")
                inputs = work / (key + "-inputs.json")
                jit = execute([xl, "run", source], work, key + "-jit", timeout)
                execute([xl, "build", source, "--input-report", inputs, "-o", image], work, key + "-build", timeout)
                verify_inputs(inputs, source, package)
                aot = execute([image], work, key + "-aot", timeout)
                if jit != aot:
                    raise ValueError(f"{key}: JIT and standalone output differ")
            print("PASS", key, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--timeout", type=int, default=300)
    args = parser.parse_args()
    root = args.root.resolve()
    with TemporaryDirectory(prefix="xlang-protocols-") as folder:
        verify(root, Path(folder).resolve(), args.timeout)
