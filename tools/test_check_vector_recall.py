"""Check that vector recall evidence rejects inconsistent workloads and hits."""
import unittest

from check_vector_recall import compare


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


if __name__ == "__main__":
    unittest.main()
