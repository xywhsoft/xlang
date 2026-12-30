"""Check XHTTP-Server connection handoff allocations in every process pair."""

import argparse
from pathlib import Path
import re
import subprocess

import check_xhttp_server_bench as driver
from check_xrt_bench import verify_pair
from check_xrt_package_inputs import digest, read


MODES = ("static", "dynamic")
CASES = driver.WORKLOADS["relay"]
PAIRS = 7
WARM = 128
SOURCES = ("bench/relay_workload.xl", "bench/relay_reference.c", "bench/relay_reference.h",
           "examples/relay_connection.xl", "src/wire.xl", "native/wire.c")


def check_counts(mode, case, counts):
    """Include the C control. A matching nonzero count would hide a changed baseline."""
    for phase in ("cold", "warm"):
        for pair in range(1, PAIRS + 1):
            for kind in ("c", "xlang"):
                allocated, resized = counts[phase][pair][kind]
                if allocated or resized:
                    raise ValueError(f"{mode}/{case} {phase} pair {pair} {kind}: "
                                     f"{allocated} allocations, {resized} reallocations")


def check_inputs(path):
    proof = read(path)
    if not proof["complete"] or proof.get("XLANG_PACKAGE_PATH"):
        raise ValueError(f"incomplete or overridden inputs at {path}")
    # Stored reports may use paths from a different OS and a removed scratch tree.
    for source in SOURCES:
        hashes = [f["sha256"].lower() for f in proof["files"]
                  if f["path"].replace("\\", "/").endswith("/xhttp-server/" + source)]
        if hashes != [digest(driver.BENCH.parent / source)]:
            raise ValueError(f"missing or stale {source} at {path}")
    image = proof["artifact"]["sha256"].lower()
    if not re.fullmatch("[0-9a-f]{64}", image):
        raise ValueError(f"invalid image digest at {path}")
    return image


def verify(records, compiler=None):
    images = set()
    for mode in MODES:
        folder = records / mode
        image = check_inputs(folder / "inputs.json")
        if image in images:
            raise ValueError("static and dynamic records use the same image")
        images.add(image)
        for case in CASES:
            if compiler is None:
                compiler = read(folder / case / "report.json")["compilerSha256"]
                if not re.fullmatch("[0-9a-f]{64}", compiler):
                    raise ValueError("invalid compiler digest")
            counts = {}
            verify_pair(folder / case, None, compiler, mode, PAIRS, WARM,
                        scenario_args=[case], counts=counts, archived_image=image)
            check_counts(mode, case, counts)


def measure(xl, records, xhttp_build=None):
    compiler = digest(xl)
    records.mkdir(parents=True)
    for mode in MODES:
        driver.measure_records(driver.measure, xl, records / mode, "relay", mode,
                               PAIRS, WARM, CASES, xhttp_build=xhttp_build)
    verify(records, compiler)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--records", required=True, type=Path, help="directory for both linkage modes")
    parser.add_argument("--xl", type=Path, help="measure into a new directory, omit to replay existing records")
    parser.add_argument("--xhttp-build", type=Path, help="build.json for precompiled XHTTP adapters")
    args = parser.parse_args()
    try:
        if args.xl:
            measure(args.xl.resolve(), args.records.absolute(), args.xhttp_build)
        elif args.xhttp_build:
            parser.error("--xhttp-build requires --xl")
        else:
            verify(args.records)
    except (KeyError, OSError, TypeError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"relay allocation check failed: {error}\n")
    print(f"Checked {len(MODES) * len(CASES) * PAIRS} relay pairs, zero cold and warm allocations and reallocations")
