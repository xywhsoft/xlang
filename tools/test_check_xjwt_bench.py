"""Offline counter checks for the XJWT reuse benchmark."""

import unittest

from check_xjwt_bench import summarize_reuse


def sample_log(first=0):
    rows = []
    for kind, size in enumerate((500, 32, 32)):
        for iteration in range(-1, 7):
            start = (first + max(0, iteration)) % 2
            for mode in (start, 1 - start):
                count = 1 if iteration == -1 else size
                rows.append(f"sample {kind} {mode} {iteration} {count} 10 1000 {count}")
        for mode in range(2):
            rows.append(f"counts {kind} {mode} 128 256 256 0 0 0")
    for kind in (1, 2):
        rows.extend([
            f"phase {kind} 0 1 5 1 0 4 400",
            f"phase {kind} 0 2 0 4 0 -4 -400",
            f"phase {kind} 0 3 0 0 0 0 0",
            f"phase {kind} 1 1 7 1 0 6 900",
            f"phase {kind} 1 2 0 4 0 -4 -400",
            f"phase {kind} 1 3 0 2 0 -2 -500",
        ])
    return "\n".join(rows)


class ReuseTests(unittest.TestCase):
    def test_close_and_scope_exit_are_distinct(self):
        data = summarize_reuse(sample_log(1), 1)
        self.assertNotIn("lifetime", data["prepared_config_sign"]["c"])
        for key in ("reuse_key", "reuse_jwks"):
            self.assertTrue(data[key]["xlang"]["measuredFirst"])
            life = data[key]["xlang"]["lifetime"]
            self.assertEqual(life["close"]["frees"], 4)
            self.assertEqual(life["scopeExit"]["frees"], 2)
            self.assertEqual(life["parse"]["liveBytesDelta"], 900)

    def test_report_must_match_measured_order(self):
        with self.assertRaisesRegex(ValueError, "timing pair order"):
            summarize_reuse(sample_log(1), 0)
        lines = sample_log().splitlines()
        lines[4], lines[5] = lines[5], lines[4]
        with self.assertRaisesRegex(ValueError, "timing pair order"):
            summarize_reuse("\n".join(lines), 0)

    def test_invalid_round_and_negative_balanced_heap_counts(self):
        with self.assertRaisesRegex(ValueError, "timing sample"):
            summarize_reuse(sample_log().replace("sample 0 0 6 ", "sample 0 0 7 "), 0)
        for row in ("-1 -1 0", "10 10 -1"):
            with self.subTest(row=row), self.assertRaisesRegex(ValueError, "heap sample"):
                summarize_reuse(sample_log().replace("256 256 0", row), 0)

    def test_missing_or_duplicate_phase(self):
        logs = sample_log()
        for modified in (logs.rpartition("\n")[0], logs + "\n" + logs.splitlines()[-1]):
            with self.subTest(), self.assertRaisesRegex(ValueError, "lifetime"):
                summarize_reuse(modified, 0)

    def test_unreleased_or_impossible_phase(self):
        for delta in ("0 1 0 -1 -500", "0 2 0 -2 -499", "0 2 0 -2 -501", "0 2 0 -1 -500"):
            with self.subTest(delta=delta), self.assertRaises(ValueError):
                summarize_reuse(sample_log().replace("0 2 0 -2 -500", delta), 0)

    def test_heap_difference_is_visible_even_with_balanced_frees(self):
        for counts in ("257 257 0", "256 256 1"):
            with self.subTest(counts=counts), self.assertRaisesRegex(ValueError, "heap activity"):
                summarize_reuse(sample_log().replace("counts 1 1 128 256 256 0",
                                                      "counts 1 1 128 " + counts), 0)


if __name__ == "__main__":
    unittest.main()
