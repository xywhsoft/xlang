"""Cross-check independent allocation totals without relying on a local SDK."""

import hashlib
import json
from pathlib import Path
import unittest

from check_xrt_allocation_platforms import compare, render


RECEIPTS = Path(__file__).resolve().parents[1] / "dev/release-materials/provenance"
LINUX = RECEIPTS / "xrt-bench-926-linux-20261230.json"


class PlatformAllocationTests(unittest.TestCase):
    def setUp(self):
        self.lin = json.loads(LINUX.read_bytes())
        self.win = json.loads((RECEIPTS / self.lin["windows"]).read_bytes())

    def test_committed_pair(self):
        rows = compare(self.win, self.lin)
        self.assertEqual(len(rows), 25)
        self.assertEqual(sum(row[0] for row in rows.values()), 250)
        self.assertEqual(sum(row[3] for row in rows.values()), 175)
        self.assertEqual(rows["xhttp-client"], (10, 6, 6, 6, ["xhttp-client/dynamic/open", "xhttp-client/static/open"]))
        self.assertEqual(len(rows["xws-server"][4]), 4)
        self.assertIn("static/dispatch_copy", render(LINUX))

    def test_reject_mixed_versions_or_different_raw_archive(self):
        for key in ("revision", "bindingsRevision", "workloadVersion", "pairs", "warm"):
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, "mixed"):
                compare(self.win, dict(self.lin, **{key: "other"}))
        for key in self.lin["evidenceSha256"]:
            if key.endswith("/records.zip"):
                self.lin["evidenceSha256"][key] = "0" * 64
        with self.assertRaisesRegex(ValueError, "evidence"):
            compare(self.win, self.lin)

    def test_reject_duplicate_and_unmeasured_cases(self):
        panel = self.lin["comparison"]
        for case in (panel["either"][-1], "z/static/missing"):
            with self.subTest(case=case), self.assertRaisesRegex(ValueError, "invalid either"):
                compare(self.win, dict(self.lin, comparison=dict(panel, either=panel["either"] + [case])))

    def test_equal_overall_totals_cannot_mask_wrong_packages(self):
        self.lin["packages"]["xhttp"]["matched"] += 1
        self.lin["packages"]["xcron"]["matched"] -= 1
        with self.assertRaisesRegex(ValueError, "incorrect counts"):
            compare(self.win, self.lin)

    def test_equal_counts_can_have_different_members(self):
        # Move a mismatch to a different scenario on Linux. Windows medians
        # cannot be used to validate the corresponding Linux pair records.
        only_win = "xacme/resident/id"
        only_lin = "xacme/resident/count"
        detail = dict(self.win["allocationPairs"])
        del detail["benchmarkSha256"]
        pairs = detail["differences"] = dict(detail["differences"])
        pairs[only_lin] = pairs.pop(only_win)
        self.lin["allocationTotals"] = {k: v for k, v in detail.items() if k != "differences"}
        panel = self.lin["comparison"]
        panel.update(either=sorted([*pairs, only_win]), windowsOnly=[only_win],
                     linuxOnly=[only_lin], detailMismatch=sorted([only_win, only_lin]))
        raw = json.dumps(detail).encode()
        pin, = [key for key in self.lin["evidenceSha256"] if key.endswith("/linux.json")]
        self.lin["evidenceSha256"][pin] = hashlib.sha256(raw).hexdigest()
        self.assertEqual(compare(self.win, self.lin, raw)["xacme"][:4], (4, 3, 3, 2))
        with self.assertRaisesRegex(ValueError, "digest"):
            compare(self.win, self.lin, raw + b" ")
        pairs[only_lin]["warm"][0]["pair"] = 0
        with self.assertRaisesRegex(ValueError, "index"):
            compare(self.win, self.lin, json.dumps(detail).encode())


if __name__ == "__main__":
    unittest.main()
