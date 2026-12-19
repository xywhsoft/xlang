"""Exercise the XSSH receipt checker with local, synthetic ABI evidence."""

import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_xssh_evidence import binding_summary, verify


def write(path, value):
    data = json.dumps(value).encode()
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return hashlib.sha256(data).hexdigest()


class Receipts(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.path = self.root / "candidate.json"
        self.audit = dict(mapping={"read": {"overloads": ["a", "b"]}}, unmapped=["write"],
                          constants={"tag": 1}, mappedRecords=["view"], codec={"exports": ["read", "write"]},
                          counts={"functions": 2}, revision="pin", inventorySha256="inventory", implementationSha256="impl")
        self.files = {f"{mode}/audit/report.json": write(self.root / mode / "audit/report.json", self.audit)
                      for mode in ("stage", "all-native", "all-source")}
        self.data = dict(root=".", revision="pin", bindings=binding_summary(self.audit), evidenceSha256=self.files)
        write(self.path, self.data)

    def test_counts(self):
        self.assertEqual(verify(self.path, {}, self.root),
                         dict(functions=1, unmapped=1, constants=1, overloads=2, records=["view"]))

    def test_partition(self):
        for wrong in (["read"], ["write", "write"], [], ["other"]):
            with self.assertRaises(ValueError):
                binding_summary(dict(self.audit, unmapped=wrong))

    def test_empty_and_duplicate_signatures(self):
        for lines in ([], ["read", "read"]):
            with self.assertRaises(ValueError):
                binding_summary(dict(self.audit, mapping={"read": {"overloads": lines}}))

    def test_historical_correction_only_applies_to_exact_receipt(self):
        self.data["bindings"]["functions"] = 0
        digest = write(self.path, self.data)
        with self.assertRaises(ValueError):
            verify(self.path, {}, self.root)
        corrections = {self.path.name: dict(receiptSha256=digest, replace={"functions": 1}, audits=self.files)}
        self.assertEqual(verify(self.path, corrections, self.root)["functions"], 1)
        write(self.path, dict(self.data, changed=True))
        with self.assertRaises(ValueError):
            verify(self.path, corrections, self.root)

    def test_audit_hash(self):
        write(self.root / "stage/audit/report.json", dict(self.audit, changed=True))
        with self.assertRaises(ValueError):
            verify(self.path, {}, self.root)

    def test_same_count_different_function(self):
        key = "all-native/audit/report.json"
        self.files[key] = write(self.root / key, dict(self.audit, mapping={"write": {"overloads": ["a", "b"]}},
                                                      unmapped=["read"]))
        write(self.path, self.data)
        with self.assertRaises(ValueError):
            verify(self.path, {}, self.root)

    def test_missing_audit(self):
        self.files.pop("stage/audit/report.json")
        write(self.path, self.data)
        with self.assertRaises(ValueError):
            verify(self.path, {}, self.root)


if __name__ == "__main__":
    unittest.main()
