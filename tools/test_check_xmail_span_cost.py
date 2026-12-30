"""Check order, measurements and cleanup for the XMAIL span probe."""

import unittest
from unittest.mock import patch

import check_xmail_span_cost as probe


def sample(i):
    return f"{i} 1 0.000002 0 0\n{i} 512 0.000512 0 0"


class SpanTests(unittest.TestCase):
    def test_balanced_positions(self):
        n = len(probe.METHODS)
        order = list(probe.schedule())
        self.assertEqual(len(order), 2 * n * n)
        for start in (0, n * n):
            block = order[start:start + n * n]
            for i in range(n):
                self.assertCountEqual(block[i * n:(i + 1) * n], range(n))
                self.assertCountEqual(block[i::n], range(n))

    def test_different_counts_and_units(self):
        report = probe.summarize(map(sample, probe.schedule()))
        self.assertEqual(set(report), set(probe.METHODS))
        for rows in report.values():
            self.assertEqual(rows["first"]["medianMicroseconds"], 2)
            self.assertEqual(rows["warm"]["medianMicroseconds"], 1)
            self.assertEqual(rows["warm"]["samples"], 12)

    def test_reject_incomplete_or_corrupt_results(self):
        samples = list(map(sample, probe.schedule()))
        for broken in (samples[1:], samples[:-1], samples + samples[:1], samples[::-1],
                       [samples[0].splitlines()[0], *samples[1:]]):
            with self.assertRaises(ValueError):
                probe.summarize(broken)
        for old, new in (("512 ", "511 "), ("0 1 ", "1 1 "), ("0 0", "1 0"), ("0 0", "0 -1"),
                         ("0.000512", "inf"), ("0.000002", "nan"), ("0.000002", "-1")):
            with self.subTest(old=old, new=new), self.assertRaises(ValueError):
                probe.summarize([samples[0].replace(old, new), *samples[1:]])

    def test_cleanup_on_build_and_measurement_failures(self):
        for fail_build in (False, True):
            def build(xl, out, *args, **kwargs):
                self.assertEqual(out.parent, kwargs["temp"])
                out.mkdir()
                image = out / "program"
                image.touch()
                if fail_build:
                    raise RuntimeError("build")
                return image, {}, {}

            with self.subTest(fail_build=fail_build), patch.object(probe, "build_installed", side_effect=build) as builder, \
                    patch.object(probe, "run", side_effect=RuntimeError("run")):
                with self.assertRaisesRegex(RuntimeError, "build" if fail_build else "run"):
                    probe.measure(None, "static")
                self.assertFalse(builder.call_args.args[1].parent.exists())


if __name__ == "__main__":
    unittest.main()
