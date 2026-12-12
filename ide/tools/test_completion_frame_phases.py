import math
import unittest

from check_completion_frames import check_phases


class CompletionPhases(unittest.TestCase):
    def setUp(self):
        self.sample = dict(requestId=3, inputToSendMs=1.25, sendToReceiveMs=4.75,
                           snapshotMs=3, receiveToRenderMs=2, renderSubmittedMs=8)

    def test_per_request_remainder(self):
        rows = [self.sample, dict(self.sample, requestId=5, snapshotMs=0)]
        self.assertTrue(check_phases(rows, True))
        self.assertEqual([s["outsideSnapshotMs"] for s in rows], [1.75, 4.75])

    def test_archived_fixtures(self):
        old = [dict(renderSubmittedMs=3)]
        self.assertFalse(check_phases(old, False))
        with self.assertRaises(ValueError):
            check_phases(old, True)
        with self.assertRaises(ValueError):
            check_phases([self.sample, *old], False)

    def test_request_order(self):
        for request in (2, 3, True, 4.0):
            with self.subTest(request=request), self.assertRaises(ValueError):
                check_phases([self.sample, dict(self.sample, requestId=request)], True)

    def test_partial_or_impossible_intervals(self):
        for key, value in (("inputToSendMs", -1), ("sendToReceiveMs", math.nan),
                           ("receiveToRenderMs", math.inf), ("renderSubmittedMs", 8.5),
                           ("snapshotMs", 5), ("snapshotMs", -1), ("snapshotMs", 3.5)):
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                check_phases([dict(self.sample, **{key: value})], False)
        for key in ("requestId", "sendToReceiveMs", "snapshotMs"):
            with self.subTest(key=key), self.assertRaises(ValueError):
                check_phases([{k: v for k, v in self.sample.items() if k != key}], False)


if __name__ == "__main__":
    unittest.main()
