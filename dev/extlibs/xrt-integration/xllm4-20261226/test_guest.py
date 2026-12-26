"""Check fail-closed parsing of the isolated Linux verification reports."""

import json
import unittest

from audit_guest import verify_trace


class GuestTrace(unittest.TestCase):
    def setUp(self):
        self.key = "xllm-session/test/model_control.xl"
        self.peer = "extlibs/xllm-session/test/model_peer.c"
        self.programs = {self.key: ("0", self.peer)}
        self.inputs = ["extlibs/" + self.key, self.peer]
        for name in ("xllm", "xllm-session"):
            stem = name.replace("-", "_")
            self.inputs.extend(f"extlibs/{name}/{file}" for file in (
                f"src/{stem}.xl", f"native/{stem}.c", f"vendor/{name}.h", "xlang.package.json"))
        self.lines = ["INSPECTED 10 a b", "BEGIN " + self.key, f'JIT {self.key} 0.45 "0"',
                      self.record(), "FINISHED 1 1", "SESSION_CHECKED", "RESULT=0"]

    def record(self, **updates):
        row = dict(jit="0", standalone="0", inputs="1" * 64, image="2" * 64, sources=self.inputs)
        return f"VERIFIED {self.key} " + json.dumps(row | updates)

    def verify(self):
        verify_trace(self.lines, {self.key: "0"}, dict.fromkeys(self.inputs),
                     self.programs, "INSPECTED 10 a b")

    def test_valid(self):
        self.verify()

    def test_missing_inputs(self):
        for name in self.inputs:
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, "compiler inputs"):
                self.lines[3] = self.record(sources=[k for k in self.inputs if k != name])
                self.verify()

    def test_bad_output_or_digest(self):
        for data in ({"jit": "1"}, {"standalone": "1"}, {"image": ""}, {"inputs": "?"}):
            with self.subTest(data=data), self.assertRaises(ValueError):
                self.lines[3] = self.record(**data)
                self.verify()

    def test_unexpected_trace(self):
        for line in ("FAILED " + self.key, self.lines[2], self.lines[3]):
            self.lines.insert(4, line)
            with self.assertRaises(ValueError):
                self.verify()
            self.lines.pop(4)
        self.lines.append("RESULT=1")
        with self.assertRaises(ValueError):
            self.verify()

    def test_missing_record(self):
        for i in range(len(self.lines)):
            saved = self.lines.pop(i)
            with self.subTest(index=i), self.assertRaises(ValueError):
                self.verify()
            self.lines.insert(i, saved)

    def test_stale_expected_result(self):
        self.programs[self.key] = ("unexpected", self.peer)
        with self.assertRaisesRegex(ValueError, "stale expectation"):
            self.verify()


if __name__ == "__main__":
    unittest.main()
