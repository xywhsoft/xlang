"""Compare the public statistics C histogram with exact binary64 fractions.

Run from a checkout root. The optional argument selects a different source tree.
Compilation and the tested package use that tree's headers.
"""
import argparse
from fractions import Fraction
import math
import os
from pathlib import Path
import random
import struct
import subprocess
import tempfile


# Pass native-endian binary64 values so decimal conversion cannot move an edge.
DRIVER = r"""
#include <stdint.h>
#include <stdio.h>
#define XRT_MODULE_VALUE_CONTAINER
#include "xrt.h"
#include "statistics_native.h"

int main(int argc, char **argv)
{
    FILE *input;
    double data[3];
    uint32_t bins;
    if (argc != 2 || !(input = fopen(argv[1], "rb"))) return 1;
    while (fread(data, sizeof(double), 3, input) == 3) {
        xvalue *samples, *counts;
        int found = -1;
        uint32_t i;
        if (fread(&bins, sizeof(bins), 1, input) != 1) return 2;
        samples = xrtValueArray();
        if (!samples) return 3;
        for (i = 0; i < 3; ++i)
            if (!xrtValueArrayAppendNew(samples, xrtValueFloat(data[i]))) return 4;
        counts = xstat_histogram(samples, bins);
        if (!counts || xrtGetError() || xrtValueCount(counts) != bins) return 5;
        for (i = 0; i < bins; ++i) {
            int64_t n;
            if (!xrtValueGetInt(xrtValueArrayAt(counts, i), &n)) return 6;
            /* Remove the two endpoints. Exactly one sample must remain. */
            n -= (i == 0) + (i == (data[0] == data[2] ? 0 : bins - 1));
            if (!n) continue;
            if (n != 1 || found != -1) return 7;
            found = (int)i;
        }
        xrtValueRelease(counts);
        xrtValueRelease(samples);
        if (found < 0) return 8;
        printf("%d\n", found);
    }
    return ferror(input) || fclose(input);
}
"""


def cases():
    for n in (1, 2, 100, 100000):
        yield 0.0, 0.0, 0.0, n
    for n in (3, 7, 49, 100, 127, 255):
        for exp in (-1074, -1022, -300, 0, 600, 1016):
            step = math.ldexp(1.0, exp)
            for k in range(1, n):
                x = k * step
                for v in (math.nextafter(x, 0.0), x, math.nextafter(x, math.inf)):
                    yield 0.0, v, n * step, n
                    yield -n * step, -v, 0.0, n
    maximum = float.fromhex("0x1.fffffffffffffp1023")
    for end in (1.0, 1e-308, maximum):
        for x in (-math.ulp(0.0), -end / 2, 0.0, end / 2, math.ulp(0.0)):
            for n in (2, 17, 100000):
                yield -end, x, end, n
    rng = random.Random(28122026)
    for _ in range(1800):
        lo, hi = sorted(math.ldexp(rng.uniform(-1, 1), rng.randint(-1073, 1023)) for _ in range(2))
        if lo == hi:
            continue
        n = rng.randint(2, 128)
        k = rng.randrange(1, n)
        nearest = float((Fraction(lo) * (n - k) + Fraction(hi) * k) / n)
        for x in (math.nextafter(nearest, lo), nearest, math.nextafter(nearest, hi)):
            yield lo, x, hi, n


def expected(lo, x, hi, n):
    if lo == hi:
        return 0
    a, b, c = map(Fraction.from_float, (lo, x, hi))
    return min(n - 1, n * (b - a) // (c - a))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, default=Path.cwd(), nargs="?")
    parser.add_argument("--cc", default=os.environ.get("CC", "gcc"))
    args = parser.parse_args()
    root = args.root.resolve()
    win = os.name == "nt"
    platform = root / "release" / ("win_x64" if win else "linux_x64")
    pkg = platform / "extlibs/statistics"
    samples = list(cases())
    with tempfile.TemporaryDirectory(prefix="statistics-bins-") as work:
        driver = Path(work) / "probe.c"
        driver.write_text(DRIVER, encoding="utf-8")
        exe = Path(work) / ("probe.exe" if win else "probe")
        fixture = Path(work) / "samples.bin"
        with fixture.open("wb") as stream:
            for row in samples:
                stream.write(struct.pack("=dddI", *row))
        libs = ["-lws2_32", "-ladvapi32", "-liphlpapi"] if win else ["-ldl", "-pthread"]
        defines = [] if win else ["-D_GNU_SOURCE"]
        subprocess.run([args.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2", *defines,
                        "-DXL_VALUE_READ_WIRE_ONLY", "-I", root / "lib/xrt",
                        "-I", platform / "include", "-I", pkg, driver,
                        pkg / "statistics_native.c", pkg / "test/xrt_runtime.c",
                        *libs, "-lm", "-o", exe], check=True, timeout=300)
        lines = subprocess.check_output([exe, fixture], timeout=300).splitlines()
    if len(lines) != len(samples):
        raise RuntimeError(f"expected {len(samples)} answers, got {len(lines)}")
    failures = 0
    for row, answer in zip(samples, lines):
        ref = expected(*row)
        if int(answer) != ref:
            if failures < 3:
                print(row, "expected", ref, "got", int(answer))
            failures += 1
    print(f"histogram: {len(samples)} cases, {failures} failures")
    return int(failures != 0)


if __name__ == "__main__":
    raise SystemExit(main())
