"""Check that vector recall evidence rejects inconsistent workloads and hits."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from check_vector_recall import compare, compare_words, verify_in_temp


class RecallTest(unittest.TestCase):
    def setUp(self):
        self.data = {i: [i] for i in range(11)}
        self.truth = [([0], set(range(10)))] * 128
        self.row = " ".join(f"{i} {i*i}" for i in range(10))
        lines = []
        for name, params in [("faiss", [1, 4, 16, 64]), ("hnswlib", [10, 32, 100, 256])]:
            lines.append(f"build {name} 10")
            for param in params:
                lines.extend([f"{name} {param} {self.row}"] * 128)
                lines.extend(f"time {name} {param} {i}" for i in [4, 1, 8, 3, 9])
        self.output = "\n".join(lines)

    def test_partial_recall_and_median(self):
        text = self.output.replace(self.row, self.row.replace("9 81", "10 100"), 1)
        result, _ = compare(text, self.data, self.truth)
        profile = result["faiss"]["curve"][0]
        self.assertEqual(profile["matched"], 1279)
        self.assertEqual(profile["medianMs"], 4)

    def test_invalid_results(self):
        for invalid in ["9 82", "8 64", "99 9801", ""]:
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                compare(self.output.replace("9 81", invalid, 1), self.data, self.truth)

    def test_missing_timing(self):
        with self.assertRaises(ValueError):
            compare(self.output.rsplit("\n", 1)[0], self.data, self.truth)

    def test_full_scan_and_high_ef(self):
        for key in ["faiss 64", "hnswlib 256"]:
            prefix = key + " " + self.row
            with self.subTest(key=key), self.assertRaises(ValueError):
                compare(self.output.replace(prefix, prefix.replace("9 81", "10 100")), self.data, self.truth)


class WordSearchTests(unittest.TestCase):
    def setUp(self):
        scores = {i: 1.0 - i / 16 for i in range(11)}
        labels = [17 * i for i in range(1, 15) if i % 5][:11]
        scores.update({label: 0.25 - i / 32 for i, label in enumerate(labels)})
        scores[85] = 0.3
        self.expected = [(scores, set(range(10)))]
        self.filtered = " ".join(f"{i} {scores[i]}" for i in labels[:10])
        self.row = " ".join(f"{i} {scores[i]}" for i in range(10))
        self.output = "\n".join(name + " " + self.row for name in ("words", "ivf4", "ivf32", "ef10", "ef100"))
        self.output += "\nfiltered32 " + self.filtered + "\nfiltered100 " + self.filtered

    def test_filtered_truth_and_rejected_labels(self):
        result, _ = compare_words(self.output, self.expected)
        self.assertEqual(result["filtered100"]["matched"], 10)
        self.assertEqual(result["filtered32"], result["filtered100"])
        self.assertEqual(result["filtered100"]["eligible"], 11)
        self.assertEqual(result["filtered100"]["queriesWithNoEligibleGlobalTop10"], 1)
        for label in ("1 0.9375", "85 0.3"):
            with self.assertRaises(ValueError):
                compare_words(self.output.replace("17 0.25", label), self.expected)
        with self.assertRaises(ValueError):
            compare_words(self.output.split("\nfiltered100")[0], self.expected)

    def test_require_exact_filtered_ivf(self):
        # The eleventh eligible result has a valid score but is not in the top ten.
        partial = " ".join(self.filtered.split()[:-2] + ["221", "-0.0625"])
        with self.assertRaises(ValueError):
            compare_words(self.output.replace("filtered32 " + self.filtered, "filtered32 " + partial), self.expected)
        result, _ = compare_words(
            self.output.replace("filtered100 " + self.filtered, "filtered100 " + partial), self.expected)
        self.assertEqual(result["filtered100"]["matched"], 9)

    def test_exhaustive_and_partial_results(self):
        partial = self.row.replace("9 0.4375", "10 0.375")
        results, _ = compare_words(self.output.replace("ivf4 " + self.row, "ivf4 " + partial), self.expected)
        self.assertEqual(results["ivf4"]["recallAt10"], 0.9)
        for prefix in ("words", "ivf32"):
            with self.assertRaises(ValueError):
                compare_words(self.output.replace(prefix + " " + self.row, prefix + " " + partial), self.expected)

    def test_bad_word_results(self):
        for pair in ("9 nan", "9 0.43", "9 1.0", "8 0.5", "11 0.4375", ""):
            with self.subTest(pair=pair), self.assertRaises(ValueError):
                compare_words(self.output.replace("9 0.4375", pair, 1), self.expected)
        for invalid in (self.output.split("\n", 1)[1], self.output + "\n" + self.output):
            with self.assertRaises(ValueError):
                compare_words(invalid, self.expected)

    def test_recall_cleanup(self):
        for failure in (None, ValueError, KeyboardInterrupt):
            with tempfile.TemporaryDirectory() as folder:
                base = Path(folder).resolve()
                with patch("check_vector_recall.exercise", return_value={}, side_effect=failure):
                    if failure:
                        with self.assertRaises(failure):
                            verify_in_temp(base, None, None)
                        self.assertEqual(list(base.iterdir()), [])
                    else:
                        receipt = verify_in_temp(base, None, None)
                        self.assertEqual(list(base.iterdir()), [receipt])


if __name__ == "__main__":
    unittest.main()
