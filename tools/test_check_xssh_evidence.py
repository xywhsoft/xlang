"""Exercise the XSSH receipt checker with local, synthetic ABI evidence."""

import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_xssh_evidence import binding_summary, verify, verify_runs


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


class RunEvidence(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.records = {}
        self.variants = ["source", "static", "dynamic", "auto"]
        self.runlog = "".join(f"demo {mode} 6 {mode}-image\n" for mode in self.variants)
        self.put("v2/stage/audit/report.json", "{}")
        self.put("v2/repeat.log", self.runlog)
        self.put("v2/linux/vm.log", "RESULT=1\n")
        self.digest = "f" * 64
        self.passed = f"PASS source demo 1 1 {self.digest}\n"
        self.log = ("XL a b c\nBUILT xssh provider\n" + self.passed + "QUALIFIED 1 1\n"
                    "xssh static called twice and unloaded\nxssh dynamic called twice and unloaded\n"
                    "SHARED demo hash\nRESULT=0\n")
        self.put("v2b/linux/vm.log", self.log)
        for mode, names in (("source", self.variants[:1]), ("native", self.variants[1:])):
            images = {name: {"imageSha256": name + "-image"} for name in names}
            case = dict(jit=names, standalone=images)
            self.put(f"v2/{mode}/report.json", json.dumps(dict(compilerSha256="xl", cases=dict(demo=case))))
        output = ["ok", "ok", "shared consumer and selected providers physically unloaded"]
        self.outputs = dict(static=dict(output=output), dynamic=dict(output=output.copy()))
        self.put("v2/shared/demo/report.json", json.dumps(dict(variants=self.outputs)))
        windows = dict(source=dict(cases=1, jit=1, standalone=1), native=dict(cases=1, jit=3, standalone=3),
                       toolchain={"xl.exe": "xl"}, shared=dict(cases=["demo"], physicalUnloads=2, callsPerVariant=2),
                       repeats=dict(cases=["demo"], variants=self.variants, runsPerVariant=6, passed=24))
        linux = dict(tools=["a", "b", "c"], providerManifestSha256="provider", qualified=dict(jit=1, standalone=1),
                     cases={"source/demo": dict(jit=1, standalone=1, reportSha256=self.digest)},
                     shared=dict(callsPerVariant=2, physicalUnloads=2, reportSha256={"demo": "hash"}))
        self.data = dict(root=".", windows=windows, linux=linux, evidenceSha256=self.records)

    def put(self, name, body):
        file = self.root / name
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(body.encode("utf8"))
        self.records[name] = hashlib.sha256(file.read_bytes()).hexdigest()

    def expect_failure(self):
        with self.assertRaises(ValueError):
            verify_runs(self.data, self.root)

    def test_successful_repeat_after_failed_guest(self):
        verify_runs(self.data, self.root)

    def test_changed_failed_guest_is_still_detected(self):
        (self.root / "v2/linux/vm.log").write_bytes(b"RESULT=2\n")
        self.expect_failure()

    def test_no_qualifying_guest(self):
        self.put("v2b/linux/vm.log", "RESULT=1\n")
        self.expect_failure()

    def test_two_qualifying_guests(self):
        self.put("v2/linux/vm.log", self.log)
        self.expect_failure()

    def test_duplicate_linux_case(self):
        self.put("v2b/linux/vm.log", self.passed + self.log)
        self.expect_failure()

    def test_missing_linux_unload(self):
        self.put("v2b/linux/vm.log", self.log.replace("dynamic called twice", "static called twice"))
        self.expect_failure()

    def test_linux_stale_report_digest(self):
        self.put("v2b/linux/vm.log", self.log.replace(self.digest, "a" * 64))
        self.expect_failure()

    def test_linux_stale_totals(self):
        self.data["linux"]["qualified"]["jit"] += 1
        self.expect_failure()

    def test_windows_stale_totals(self):
        self.data["windows"]["native"]["standalone"] += 1
        self.expect_failure()

    def test_windows_wrong_executable(self):
        self.put("v2/repeat.log", self.runlog.replace("static-image", "auto-image"))
        self.expect_failure()

    def test_duplicate_repeat(self):
        self.put("v2/repeat.log", self.runlog.replace("dynamic", "static"))
        self.expect_failure()

    def test_missing_windows_unload(self):
        self.outputs["static"]["output"].pop()
        self.put("v2/shared/demo/report.json", json.dumps(dict(variants=self.outputs)))
        self.expect_failure()

    def test_evidence_must_stay_under_root(self):
        self.data["root"] = ".."
        self.expect_failure()

    def test_relative_escape(self):
        self.records["../outside.json"] = self.digest
        self.expect_failure()


if __name__ == "__main__":
    unittest.main()
