"""Regression tests for XCRON's raw C, adapter, checked C and xlang comparison."""

from pathlib import Path
import unittest

from check_xcron_cost import CLIENTS, ORDERS, samples, summarize, verify_inputs


def transcript(order):
    return "\n".join(f"{k} {n} {(k + 1) * n / 1000000} 0 0" for n in (128, 128, 256) for k in order)


class CostTests(unittest.TestCase):
    def test_all_orders_and_only_measured_samples(self):
        rows = [dict(args=["256", str(i)], stdout=transcript(order)) for i, order in enumerate(ORDERS)]
        self.assertEqual(len(set(ORDERS)), 24)
        for item in rows:
            item["stdout"] = item["stdout"].replace(" 128 0.", " 128 10.")
        result = summarize(rows, 256)
        self.assertEqual(result["rounds"], 24)
        self.assertEqual(result["medianNanoseconds"], dict(zip(CLIENTS, (1000, 2000, 3000, 4000))))
        self.assertAlmostEqual(result["medianPairedXlangRatio"]["checked"], 4 / 3)
        with self.assertRaisesRegex(ValueError, "24"):
            summarize(rows[:-1], 256)
        with self.assertRaisesRegex(ValueError, "permutation"):
            summarize(rows[::-1], 256)

    def test_corrupt_round(self):
        order = ORDERS[0]
        lines = transcript(order).splitlines()
        for k, value in [(0, "2"), (1, "0"), (2, "-1"), (2, "nan"), (2, "inf"), (3, "1"), (4, "1")]:
            for phase in range(3):
                copy = lines[:]
                fields = copy[4 * phase].split()
                fields[k] = value
                copy[4 * phase] = " ".join(fields)
                with self.subTest(k=k, value=value, phase=phase), self.assertRaises(ValueError):
                    samples("\n".join(copy), order, 256)
        with self.assertRaises(ValueError):
            samples("\n".join(lines[:-1]), order, 256)

    def test_compiler_inputs(self):
        src, c, header, lib, dll = [Path(k).resolve() for k in ("app.xl", "ref.c", "ref.h", "lib.a", "lib.dll")]
        providers = dict(static=lib, dynamic=dll)
        hashes = {k: k.stem for k in [src, c, header, lib]}
        args = hashes, providers, "static", [src, c]
        rows = [dict(path=str(k), sha256=h) for k, h in hashes.items()]
        tcc = dict(complete=True, files=rows)
        verify_inputs(tcc, *args)
        for data in (dict(tcc, complete=False), dict(tcc, files=rows[:-1]),
                     dict(tcc, XLANG_PACKAGE_PATH="other"),
                     dict(tcc, files=rows + [dict(path=str(dll), sha256="bad")])):
            with self.assertRaises(ValueError):
                verify_inputs(data, *args)
        clang = dict(tcc, files=rows[:1])
        plan = dict(backend="clang", optimization="-O2", links=[str(lib)], loadlibs=[],
                    projectSources=[str(c)], cSources=[])
        verify_inputs(clang, *args, plan)
        for override in (dict(backend="tcc"), dict(optimization="-O0"), dict(links=[str(dll)]),
                         dict(loadlibs=[str(dll)]), dict(projectSources=[])):
            with self.assertRaises(ValueError):
                verify_inputs(clang, *args, dict(plan, **override))
        with self.assertRaises(ValueError):
            verify_inputs(dict(clang, files=[]), *args, plan)


if __name__ == "__main__":
    unittest.main()
