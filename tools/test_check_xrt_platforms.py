"""Reject mixed XRT platform evidence, even when the two counts agree."""

from copy import deepcopy
import hashlib
import io
from pathlib import Path
import tarfile
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

from check_xrt_portable import tree_digest
from check_xrt_platforms import check_installation, checked_package, check_sources, compare, kit_sources


class PlatformTest(unittest.TestCase):
    def setUp(self):
        sample = dict(assertions=1, jit="lib 1", standalone="lib 1", imageSha256="1" * 64,
                      inputsSha256="2" * 64, programSha256="3" * 64)
        entry = dict(packageSha256="a", excluded={}, checked=dict(functions=["f"], fields=["s.value"]),
                     languageConstants=dict(matched={"N": 2}, missing=[]), constantRuns=sample,
                     includes=[], selectedFeatures={}, probeSha256="probe",
                     providers=dict(local=1, dependencies={}, sharedSha256="so", staticSha256="a"))
        native = dict(platform="linux_x64", sdkXrtHeaderSha256="sdk",
                      shared=dict(file="lib.so", sha256="so"), static=dict(file="lib.a", sha256="a"))
        self.abi = dict(packages={"lib": entry}, sdkSha256="sdk")
        self.kit = dict(packages={"lib": dict(sha256="a", native=native)})
        self.files = {"extlibs/lib/lib.so": "so", "extlibs/lib/lib.a": "a"}
        self.graph = dict(packages={"lib": dict(packageSha256="a", declared=1, paths={"f": ["call", "f"]},
                                                untraced=[])})
        self.inventory = dict(products={"lib": dict(uniqueNames={"functions": 1})})

    def check(self):
        return checked_package("lib", "linux_x64", self.kit, self.files, self.abi, self.graph, self.inventory)

    def test_each_native_provider_must_belong_to_the_kit(self):
        self.assertEqual(self.check()["providers"]["local"], 1)
        self.files["extlibs/lib/lib.a"] = "stale"
        with self.assertRaisesRegex(ValueError, "static"):
            self.check()

    def test_constants_require_both_outputs(self):
        self.abi["packages"]["lib"]["constantRuns"]["standalone"] = "lib 0"
        with self.assertRaisesRegex(ValueError, "constant runs"):
            self.check()

    def test_empty_and_unaccounted_paths_are_rejected(self):
        self.graph["packages"]["lib"]["paths"]["f"] = []
        with self.assertRaisesRegex(ValueError, "empty route"):
            self.check()
        self.graph["packages"]["lib"]["paths"].clear()
        with self.assertRaisesRegex(ValueError, "incomplete language mapping"):
            self.check()

    def test_same_number_of_different_identities_never_matches(self):
        left = dict(rows={"lib": self.check()})
        for field, value in [("checked", dict(functions=["g"], fields=["s.value"])),
                             ("paths", {"f": ["other", "f"]}), ("constants", {"N": 3})]:
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "different " + field):
                right = deepcopy(left)
                right["rows"]["lib"][field] = value
                compare(left, right)

    def test_reports_cannot_be_mixed_with_a_newer_inventory(self):
        name = "extlibs/lib/src/text.xl"
        raw = {name: b"a" * 32}
        kit = dict(runtimeSha256=tree_digest(raw), packages={"lib": dict(sha256=tree_digest(raw, "extlibs/lib/"))})
        check_installation(kit, {name: raw[name].hex()})
        with self.assertRaisesRegex(ValueError, "audited runtime"):
            check_installation(kit, {name: "b" * 64})
        kit["packages"]["lib"]["sha256"] = "c" * 64
        with self.assertRaisesRegex(ValueError, "wrong package files"):
            check_installation(kit, {name: raw[name].hex()})

    def test_archive_members_are_bound_to_inventory(self):
        with TemporaryDirectory() as temp:
            member = "extlibs/lib/src/text.xl"
            files = {member: hashlib.sha256(b"text").hexdigest()}
            for kind in ("zip", "tar.gz"):
                path = Path(temp) / ("trial." + kind)
                if kind == "zip":
                    with ZipFile(path, "w") as out:
                        out.writestr("trial/" + member, b"text")
                else:
                    with tarfile.open(path, "w:gz") as out:
                        info = tarfile.TarInfo("trial/" + member)
                        info.size = 4
                        out.addfile(info, io.BytesIO(b"text"))
                self.assertEqual(kit_sources(path, files), files)
                with self.assertRaisesRegex(ValueError, "input changed"):
                    kit_sources(path, {member: "stale"})
                with self.assertRaisesRegex(ValueError, "missing"):
                    kit_sources(path, dict(files, extra="missing"))

    def test_example_bytes_and_normalized_sources(self):
        sample, code, header = "extlibs/lib/examples/run.xl", "extlibs/lib/src/lib.xl", "extlibs/lib/include/lib_host.h"
        files = {sample: "lesson", code: "code", header: "old"}
        left = dict(files=files, sources=files)
        right = dict(files=files.copy(), sources=files.copy())
        right["files"][code] = "crlf"
        right["files"][header] = right["sources"][header] = "new"
        self.assertEqual(check_sources(left, right), dict(examples=1, languageFiles=2, lineEndings=1,
                                                        windowsOnly=[], differingNativeSources=[header]))
        extra = "extlibs/lib/vendor/win_stack_probe.S"
        left["sources"][extra] = "windows"
        self.assertEqual(check_sources(left, right)["windowsOnly"], [extra])
        right["files"][sample] = "edited"
        with self.assertRaisesRegex(ValueError, "example bytes"):
            check_sources(left, right)
        right["sources"][code] = "other"
        with self.assertRaisesRegex(ValueError, "xlang sources"):
            check_sources(left, right)
        del right["sources"][code]
        with self.assertRaisesRegex(ValueError, "source sets"):
            check_sources(left, right)


if __name__ == "__main__":
    unittest.main()
