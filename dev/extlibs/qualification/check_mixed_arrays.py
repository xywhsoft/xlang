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
        with tempfile.TemporaryDirectory(prefix="array-case-", dir=work) as path:
            return check_case(inputs, Path(path))

    def check_case(inputs, case):
        source = inputs[0]
        target = case / ("program.exe" if os.name == "nt" else "program")
        env = dict(os.environ, XLANG_PACKAGE_PATH=str(runtime / "extlibs"),
                   TMP=str(case), TEMP=str(case), TMPDIR=str(case))

        def invoke(*command):
            result = subprocess.run(command, cwd=case, env=env, capture_output=True, timeout=360)
            if result.returncode:
                raise RuntimeError(f"exit {result.returncode} {(result.stderr + result.stdout)[:900]!r}")
            return result.stdout.replace(b"\r\n", b"\n")

        errors = []
        output = {}
        for stage, command in (
            ("check", (cli, "check", *inputs)),
            ("jit", (cli, "run", *inputs)),
            ("build", (cli, "build", *inputs, "-o", target)),
            ("exe", (target,)),
        ):
            try:
                output[stage] = invoke(*command)
            except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
                errors.append(f"{stage}: {error}")
                # Only positive cases reach this runner. A failed JIT must not hide AOT failures.
                if stage != "jit":
                    break
        if not errors and output["jit"] != output["exe"]:
            errors.append(f"JIT {output['jit'][:320]!r} vs executable {output['exe'][:320]!r}")
        print("FAIL" if errors else "PASS", source.name, ",".join(output), flush=True)
        if errors:
            return source.name + " " + "; ".join(errors)

    with ThreadPoolExecutor(jobs) as pool:
        failures = [error for error in pool.map(check, INPUTS) if error]
    if failures:
        raise RuntimeError(f"{len(failures)} of {len(INPUTS)} comparison cases failed\n" + "\n".join(failures))
    print(f"PASS {len(INPUTS)} dynamic comparison cases")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, default=ROOT / ("release/win_x64" if os.name == "nt" else "release/linux_x64"))
    parser.add_argument("--cli", type=Path, required=True)
    parser.add_argument("--jobs", type=int, choices=(1, 2), default=1)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="mixed-arrays-") as directory:
        verify(args.cli.resolve(), args.runtime.resolve(), Path(directory), args.jobs)
