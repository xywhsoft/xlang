from hashlib import sha256
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import warnings
from zipfile import ZipFile

import check_xrt_profile_archives as profiles


def encoded(value):
    return json.dumps(value).encode()


def checksum(value):
    return sha256(value).hexdigest()


class ProfileArchives(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.base = Path(temporary.name)
        self.folder = self.base / "profiles"
        self.folder.mkdir()
        self.receipt = self.base / "receipt.json"
        suites = patch.object(profiles, "SUITES", {"check": ("x", "tool.py", "report.json", [])})
        suites.start()
        self.addCleanup(suites.stop)
        self.counter = dict(dataSha256=checksum(b"data"), calls={"open": 1})
        self.save("stage.json", dict(revision="rev", examples={
            "extlibs/x/examples/nested/start.xl": dict(role="program", passed=True, sha256="example"),
            "extlibs/x/examples/common.xl": dict(role="support"),
            "extlibs/xacme/examples/account.xl": dict(role="program")}))
        sources = {"lib/bindings/x/test/start.xl": "test"}
        self.save("profiles/inputs.json", dict(inputSha256=self.hash("stage.json"), sources=sources, suites={"x": 1}))
        note = "providers/x/obj.gcno"
        self.zip("notes", {note: b"notes"})
        target = dict(platform="win_x64", revision="rev")
        provider = dict(file=note, sha256=checksum(b"notes"), package="x")
        provider_hash = self.save("profiles/providers.json", dict(**target, notes=dict(obj=provider), packages={"x": {}}))
        inputs = dict(providers=provider_hash, inventory="decl")
        declarations = {"open": [{"name": "open"}]}
        row = dict(declarations=declarations["open"], observation="ownExamples",
                   language=dict(kind="paths"), provider="x", callsByExamplePackage={"x": 1})
        table = dict(revision="rev", product="x", functions=declarations)
        for filename, key, source, manifest in [("examples", "nested/start", "example", "report.json"),
                                                ("contracts", "start", "test", "contracts.json")]:
            record = dict(sourceSha256=source, outputSha256=checksum(b"ok"))
            group = dict(providers={"x": self.counter}, cases={key: record}, sourcesSha256=sources)
            counts = encoded(group)
            result = profiles.summarize({"x": declarations}, {"x": group})
            data = dict(**target, groupSha256=dict(x=checksum(counts)), packages=result, inventorySha256="decl",
                        providersSha256=provider_hash, totals=profiles.profile_totals({"x": group}, result))
            self.save("profiles/" + manifest, data)
            self.zip(filename, {manifest: encoded(data), "declarations/x.json": encoded(table),
                                "x/counts.json": counts, "x/counters/obj.gcda": b"data",
                                "x/" + key + "/stdout": b"ok", "x/" + key + "/stderr": b""})
        inputs.update(calls=self.hash("profiles/report.json"))
        evidence = dict(**target, packages=dict(x=dict(functions={"open": row}, observations=dict(ownExamples=1))),
                        inputsSha256=inputs, summary=dict(ownExamples=1, declared=1, programs=1))
        self.save("profiles/joined.json", evidence)
        suite = dict(inputs=dict(suite="check", args=[], providersSha256=provider_hash),
                     providers={"x": self.counter}, reportSha256=checksum(b"runner"))
        hashes = dict(check=checksum(encoded(suite)))
        inputs = dict(inputs, suites=self.save("profiles/suites.json", hashes),
                      contracts=self.hash("profiles/contracts.json"))
        self.zip("specialists", {"suites.json": encoded(hashes), "check/counts.json": encoded(suite),
                                 "check/counters/obj.gcda": b"data", "check/run/report.json": b"runner"})
        expected = profiles.observations(evidence, {"x": group}, {"check": suite}, data)
        self.merged = dict(**target, **expected, inputsSha256=inputs, examplePrograms=1, contractPrograms=1,
                           suites=["check"])
        self.save("profiles/merged.json", self.merged)
        self.expected = dict(summary=expected["summary"], examples=1, contracts=1, groups=3, profiles=3)
        self.pin()
        counters = patch.object(profiles, "collect_hits", side_effect=self.measure)
        self.gcov = counters.start()
        self.addCleanup(counters.stop)

    def hash(self, name):
        return checksum((self.base / name).read_bytes())

    def save(self, name, value):
        (self.base / name).write_bytes(encoded(value))
        return self.hash(name)

    def zip(self, name, files):
        with ZipFile(self.folder / (name + ".zip"), "w") as stream:
            for path, value in files.items():
                stream.writestr(path, value)

    def pin(self):
        files = [self.base / "stage.json", *self.folder.iterdir()]
        self.save("receipt.json", dict(schema=2, evidenceRoot="moved", profiles="profiles", stageReport="stage.json",
                                       sharedProviderHits={}, equivalentTargets={},
                                       evidenceSha256={p.relative_to(self.base).as_posix(): self.hash(p) for p in files},
                                       platform="win_x64", revision="rev", summary=self.expected["summary"],
                                       inputsSha256=self.merged["inputsSha256"],
                                       examples=json.loads((self.folder / "joined.json").read_bytes())["summary"],
                                       programs=dict(examples=1, contracts=1, contractGroups=1, suites=["check"]),
                                       byPackage={"x": self.merged["packages"]["x"]["summary"]},
                                       replay=self.expected))

    def measure(self, notes, root, raw, timeout):
        self.assertEqual((root / notes["obj"]["file"]).read_bytes(), b"notes")
        self.assertEqual((raw / "obj.gcda").read_bytes(), b"data")
        return dict(x=self.counter)

    def test_relocated_tree_and_nested_program(self):
        before = set(self.base.rglob("*"))
        self.assertEqual(profiles.verify(self.receipt, self.base), self.expected)
        self.assertEqual(set(self.base.rglob("*")), before)
        self.assertEqual(self.gcov.call_count, 3)
        self.assertFalse(self.gcov.call_args.args[1].exists())

    def test_unpinned_bytes_rejected_before_gcov(self):
        (self.folder / "notes.zip").write_bytes(b"wrong")
        with self.assertRaisesRegex(ValueError, "changed observation file"):
            profiles.verify(self.receipt, self.base)
        self.gcov.assert_not_called()

    def test_changed_package_total(self):
        data = json.loads(self.receipt.read_bytes())
        data["byPackage"]["x"]["observed"] += 1
        self.save("receipt.json", data)
        with self.assertRaisesRegex(ValueError, "different receipt totals"):
            profiles.verify(self.receipt, self.base)
        self.gcov.assert_not_called()

    def test_wrong_receipt_details_rejected_before_gcov(self):
        original = self.receipt.read_bytes()
        for key, field in (("programs", "contractGroups"), ("programs", "suites"),
                           ("inputsSha256", "inventory"), ("examples", "ownExamples")):
            with self.subTest(key=key, field=field):
                data = json.loads(original)
                data[key][field] = 0
                self.save("receipt.json", data)
                with self.assertRaisesRegex(ValueError, "different receipt totals"):
                    profiles.verify(self.receipt, self.base)
        self.gcov.assert_not_called()

    def test_original_receipt_and_incomplete_new_receipt(self):
        data = json.loads(self.receipt.read_bytes())
        for key in ("programs", "examples", "inputsSha256", "sharedProviderHits", "equivalentTargets"):
            del data[key]
        self.save("receipt.json", data)
        with self.assertRaisesRegex(ValueError, "incomplete profile receipt"):
            profiles.verify(self.receipt, self.base)
        del data["schema"]
        self.save("receipt.json", data)
        self.assertEqual(profiles.verify(self.receipt, self.base), self.expected)

    def test_same_symbol_in_two_packages_keeps_both_providers(self):
        data = json.loads(self.receipt.read_bytes())
        for field, key in (("sharedProviderHits", "sharedProviderHits"), ("equivalentTargets", "equivalentTarget")):
            with self.subTest(field=field):
                merged = dict(self.merged)
                merged["packages"] = {name: dict(functions={"open": {key: value}})
                                      for name, value in (("x", 1), ("y", 2))}
                data[field] = {"x/open": 1, "y/open": 2}
                profiles.check_receipt_details(data, merged, self.folder)
                del data[field]["x/open"]
                with self.assertRaisesRegex(ValueError, field):
                    profiles.check_receipt_details(data, merged, self.folder)
                data[field] = {}

    def test_recompute_example_categories_after_repin(self):
        original = (self.folder / "joined.json").read_bytes()
        for target in ("symbol", "package", "summary"):
            with self.subTest(target=target):
                data = json.loads(original)
                product = data["packages"]["x"]
                if target == "symbol":
                    product["functions"]["open"]["observation"] = "otherExamplesOnly"
                elif target == "package":
                    product["observations"] = {"otherExamplesOnly": 1}
                else:
                    data["summary"]["programs"] += 1
                self.save("profiles/joined.json", data)
                self.pin()
                with self.assertRaisesRegex(ValueError, "different (origins|example)"):
                    profiles.verify(self.receipt, self.base)

    def test_zero_and_missing_counters_cannot_be_swapped(self):
        rows = dict(close=dict(observation="noCounter", callsByExamplePackage={}),
                    open=dict(observation="zero", callsByExamplePackage={}),
                    read=dict(observation="otherExamplesOnly", callsByExamplePackage={"y": 1}))
        states = dict(noCounter=1, zero=1, otherExamplesOnly=1)
        evidence = dict(packages=dict(x=dict(functions=rows, observations=states)),
                        summary=dict(states, declared=3, programs=1))
        counts = dict(hits={"read": {"y": 1}}, noCounter=["close"])
        report = dict(packages={"x": counts}, totals=dict(programs=1))
        profiles.check_example_observations(evidence, report)
        counts["noCounter"] = ["open"]
        with self.assertRaisesRegex(ValueError, "different origins"):
            profiles.check_example_observations(evidence, report)

    def test_missing_or_changed_member(self):
        path = self.folder / "contracts.zip"
        with ZipFile(path) as archive:
            files = {p: archive.read(p) for p in archive.namelist()}
        for key in ("x/start/stdout", "x/counters/obj.gcda", "x/counts.json"):
            with self.subTest(key=key):
                self.zip("contracts", dict(files, **{key: b"changed"}))
                self.pin()
                with self.assertRaisesRegex(ValueError, "changed archive member"):
                    profiles.verify(self.receipt, self.base)
        del files["x/counters/obj.gcda"]
        self.zip("contracts", files)
        self.pin()
        with self.assertRaisesRegex(ValueError, "different counter set"):
            profiles.verify(self.receipt, self.base)

    def test_duplicate_member(self):
        with ZipFile(self.folder / "examples.zip", "a") as archive, warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            archive.writestr("x/counts.json", b"{}")
        self.pin()
        with self.assertRaisesRegex(ValueError, "duplicate archive member"):
            profiles.verify(self.receipt, self.base)

    def test_recomputed_counts_and_origins(self):
        self.counter["calls"]["open"] = 2
        with self.assertRaisesRegex(ValueError, "gcov counts differ"):
            profiles.verify(self.receipt, self.base)
        self.assertFalse(self.gcov.call_args.args[1].exists())
        self.counter["calls"]["open"] = 1
        self.merged["packages"]["x"]["functions"]["open"]["suites"] = []
        self.save("profiles/merged.json", self.merged)
        self.pin()
        with self.assertRaisesRegex(ValueError, "different combined observations"):
            profiles.verify(self.receipt, self.base)

    def test_bad_note_name(self):
        with ZipFile(self.folder / "notes.zip") as archive:
            with self.assertRaisesRegex(ValueError, "invalid counter stem"):
                profiles.restore_notes(archive, {"../obj": {}}, self.folder)


if __name__ == "__main__":
    unittest.main()
