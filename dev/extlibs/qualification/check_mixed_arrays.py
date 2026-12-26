"""Exercise dynamic Array and dict equality on original extension cases and independent producers."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[3]
BLOCKERS = ROOT / "dev/extlib_blockers"
CASES = ROOT / "test/cases"
INPUTS = (
    (BLOCKERS / "native_array_equality.xl", BLOCKERS / "native_array_equality_c.c"),
    (BLOCKERS / "native_array_domain.xl", BLOCKERS / "native_array_domain_c.c"),
    (BLOCKERS / "native_object_equality.xl", BLOCKERS / "native_object_equality_c.c"),
    (BLOCKERS / "money_split_array_equality.xl",),
    (BLOCKERS / "shellwords_split_array_equality.xl",),
    (BLOCKERS / "shellwords_join_var_array_projection.xl",),
    (CASES / "extlib_money.xl",),
    (CASES / "extlib_money_boundaries.xl",),
    (CASES / "extlib_shellwords.xl",),
    (CASES / "stdlib_bytes_dynamic_equality_trim.xl",),
    (CASES / "stdlib_checked_bytes_trim.xl",),
    (CASES / "stdlib_nullable_bytes_cast_trim.xl",),
    (CASES / "xlir_dynamic_compare_contract.xl",),
)


def verify(cli, runtime, work, jobs):
    def check(inputs):
        source = inputs[0]
        case = work / source.stem
        case.mkdir()
        target = case / ("program.exe" if os.name == "nt" else "program")
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(runtime / "extlibs"),
                   TMP=str(case), TEMP=str(case), TMPDIR=str(case))

        def invoke(*command):
            result = subprocess.run(command, cwd=ROOT, env=env, capture_output=True, timeout=360)
            if result.returncode:
                raise RuntimeError(f"{source.name} {command} exited {result.returncode} "
                                   f"{(result.stderr + result.stdout)[:900]!r}")
            return result.stdout.replace(b"\r\n", b"\n")

        invoke(cli, "check", *inputs)
        expected = invoke(cli, "run", *inputs)
        invoke(cli, "build", *inputs, "-o", target)
        actual = invoke(target)
        if expected != actual:
            raise RuntimeError(f"{source.name} JIT {expected[:320]!r} vs executable {actual[:320]!r}")
        print("PASS", source.name, flush=True)

    with ThreadPoolExecutor(jobs) as pool:
        list(pool.map(check, INPUTS))
    print(f"PASS {len(INPUTS)} dynamic comparison cases")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, default=ROOT / "release/win_x64")
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--jobs", type=int, choices=(1, 2), default=1)
    args = parser.parse_args()
    base = ROOT / "build/test"
    base.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="mixed-arrays-", dir=base) as directory:
        verify(args.cli.resolve(), args.runtime.resolve(), Path(directory), args.jobs)
