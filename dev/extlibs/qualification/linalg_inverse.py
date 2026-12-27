"""Verify linalg's inverse2 C outputs over a wide range of binary64 exponents."""
from fractions import Fraction
from pathlib import Path
import argparse
import ctypes
import math
import random
import sys

D = ctypes.c_double
SENTINELS = (11.0, 22.0, 33.0, 44.0)


def matrices():
    rng = random.Random(0x1A2B2026)
    for exponent in (-1022, -600, -100, 0, 100, 600, 1023):
        x = math.ldexp(1.0, exponent)
        yield (x, -x, x, -x)
        yield (x, x, x, math.nextafter(x, math.inf))
    for _ in range(10000):
        yield tuple(math.ldexp(rng.uniform(-1, 1), rng.randint(-1073, 1023)) for _ in range(4))


def expected(values):
    a, b, c, d = map(Fraction.from_float, values)
    p, q = a * d, b * c
    det = p - q
    if abs(det) <= 4 * Fraction(sys.float_info.epsilon) * (abs(p) + abs(q)):
        return "singular", None
    # Avoid judging almost cancelling products with a fixed ULP bound.
    if abs(det) * 16 < abs(p) + abs(q):
        return "skipped", None
    try:
        return "finite", [float(v / det) for v in (d, -b, -c, a)]
    except OverflowError:
        return "overflow", None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path, help="shared library built as in linalg/test/check.ps1 or check.sh")
    args = parser.parse_args()
    library = ctypes.CDLL(str(args.library.resolve()))
    inverse = library.xlin_inverse2_into
    inverse.argtypes = [D] * 4 + [ctypes.POINTER(D)] * 4
    inverse.restype = ctypes.c_int
    counts = dict(finite=0, overflow=0, singular=0, skipped=0)
    failed = 0
    for values in matrices():
        category, refs = expected(values)
        counts[category] += 1
        if category == "skipped":
            continue
        result = [D(value) for value in SENTINELS]
        ok = inverse(*values, *(ctypes.byref(x) for x in result))
        actual = tuple(x.value for x in result)
        if refs is None:
            passed = ok == 0 and actual == SENTINELS
        else:
            passed = ok == 1 and all(math.isfinite(v) and abs(v - ref) <= 32 * math.ulp(ref)
                                     for v, ref in zip(actual, refs))
        if not passed:
            failed += 1
            if failed <= 3:
                print(category, [v.hex() for v in values], "expected", refs, "got", ok, actual)
    print("inverse2", counts, "failed", failed)
    return int(failed != 0)


if __name__ == "__main__":
    raise SystemExit(main())
