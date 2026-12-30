"""Measure XMAIL Buffer borrowing separately from multipart parsing in real standalone programs."""

import argparse
import json
import math
from pathlib import Path
from statistics import median
from tempfile import TemporaryDirectory

from check_xhttp_server_bench import build_installed
from check_xjwt import run, sha256
from check_xmail_content import check_installed


SOURCE = Path(__file__).resolve().parents[1] / "test/xrt/mail_span_cost.xl"
METHODS = ("bytes-view", "bytes-span", "buffer-read", "buffer-write", "part-info", "part-into")
REFERENCE = SOURCE.with_name("mail_span_reference.c")
WARM = 512


def schedule():
    """Give each method every position once in each direction."""
    for direction in (1, -1):
        for start in range(len(METHODS)):
            for offset in range(len(METHODS)):
                yield (start + direction * offset) % len(METHODS)


def summarize(samples):
    rows = {name: {"first": [], "warm": []} for name in METHODS}
    for expected, stdout in zip(schedule(), samples, strict=True):
        phases = rows[METHODS[expected]]
        for phase, count, line in zip(phases, (1, WARM), stdout.splitlines(), strict=True):
            key, actual, seconds, allocations, reallocations = line.split()
            micros = float(seconds) * 1e6 / count
            if (int(key) != expected or int(actual) != count or not math.isfinite(micros) or micros < 0
                    or int(allocations) != 0 or int(reallocations) != 0):
                raise ValueError(f"invalid or allocating {METHODS[expected]} {phase} sample: {line}")
            phases[phase].append(micros)
    return {
        name: {phase: {"samples": len(times), "medianMicroseconds": median(times),
                       "microsecondsRange": [min(times), max(times)]}
               for phase, times in phases.items()}
        for name, phases in rows.items()
    }


def measure(xl, mode):
    with TemporaryDirectory(prefix="xmail-span-") as folder:
        root = Path(folder).resolve()
        image, env, proof = build_installed(
            xl, root / "case", "mail-span", mode, source=SOURCE, reference=REFERENCE,
            peers=("xmail",), temp=root)
        samples = [run([image, str(method)], image.parent, env, timeout=90) for method in schedule()]
        return dict(proof, samples=samples, measurements=summarize(samples))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    xl = args.xl.resolve(strict=True)
    check_installed(xl.parent / "extlibs/xmail")
    sources = [SOURCE, REFERENCE, SOURCE.with_suffix(".h")]
    report = dict(warm=WARM, methods=METHODS, sources={p.name: sha256(p) for p in sources},
                  modes={mode: measure(xl, mode) for mode in ("dynamic", "static")})
    with args.report.open("x", encoding="utf8", newline="\n") as stream:
        json.dump(report, stream, indent=2)
        stream.write("\n")
    print(args.report)


if __name__ == "__main__":
    main()
