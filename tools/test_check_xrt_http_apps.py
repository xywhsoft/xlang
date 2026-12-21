"""Prove that HTTP application checks bind to the installed package variants."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_xrt_http_apps import selected_packages, sha256


class SelectedPackageTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.packages = Path(temp.name).resolve()
        self.root = self.packages / "xhttp"
        self.main = self.root / "xlang.package.json"
        self.other = self.root / "native/static/xlang.package.json"
        self.other.parent.mkdir(parents=True)
        self.lib = self.other.parent / "libhttp.a"
        self.lib.write_bytes(b"fixture")
        self.data = dict(name="xhttp", version="1", abiVersion="2", dependencies=[])
        self.inputs = {}

    def manifest(self, path, **changes):
        path.write_text(json.dumps(dict(self.data, **changes)), encoding="utf8")
        self.inputs[path] = sha256(path)

    def pair(self):
        self.manifest(self.main, native={"variants": {"static": "native/static/xlang.package.json"}})
        self.manifest(self.other, native={"linkage": "static", "sha256": sha256(self.lib)},
                      links=["./libhttp.a"])
        self.inputs[self.lib] = sha256(self.lib)

    def select(self):
        return selected_packages(self.packages, ("xhttp",), self.inputs)

    def test_plain_source_cannot_pick_up_an_extra_manifest(self):
        self.manifest(self.main)
        self.assertEqual(self.select(), ({"xhttp": sha256(self.main)}, {}))
        self.manifest(self.other)
        self.assertRaisesRegex(ValueError, "unexpected package", self.select)

    def test_empty_native_descriptor_in_legacy_source_package(self):
        self.manifest(self.main, native={"singleton": False, "loadName": "", "version": ""})
        self.assertEqual(self.select(), ({"xhttp": sha256(self.main)}, {}))
        self.manifest(self.main, native={"singleton": False, "loadName": "stale", "version": ""})
        self.assertRaisesRegex(ValueError, "no static variant", self.select)

    def test_dynamic_requires_the_installed_image_and_no_extra_manifest(self):
        image = self.root / "provider.dll"
        image.write_bytes(b"fixture")
        self.manifest(self.main, native={"linkage": "dynamic", "loadName": image.name,
                                        "sha256": sha256(image)}, links=[image.name])

        def dynamic():
            return selected_packages(self.packages, ("xhttp",), self.inputs, dynamic=True)

        self.assertRaisesRegex(ValueError, "installed dynamic", dynamic)
        self.inputs[image] = sha256(image)
        self.assertEqual(dynamic()[1], {"xhttp": sha256(image)})
        self.manifest(self.other)
        self.assertRaisesRegex(ValueError, "unexpected package", dynamic)

    def test_native_auto_accepts_only_the_recorded_static_pair(self):
        self.pair()
        self.assertEqual(self.select(), ({"xhttp": sha256(self.main)}, {"xhttp": sha256(self.lib)}))
        for path in (self.main, self.other, self.lib):
            with self.subTest(path=path):
                self.inputs[path] = "0" * 64
                self.assertRaises(ValueError, self.select)
                self.inputs[path] = sha256(path)

    def test_replacing_the_archive_invalidates_the_build(self):
        self.pair()
        self.lib.write_bytes(b"changed")
        self.inputs[self.lib] = sha256(self.lib)
        self.assertRaisesRegex(ValueError, "installed archive", self.select)

    def test_variant_requires_same_dependencies_and_abi(self):
        self.pair()
        for change in ({"abiVersion": "3"}, {"dependencies": [{"name": "xwork"}]}):
            with self.subTest(change=change):
                self.manifest(self.other, native={"linkage": "static", "sha256": sha256(self.lib)},
                              links=["./libhttp.a"], **change)
                self.assertRaisesRegex(ValueError, "incompatible static", self.select)


if __name__ == "__main__":
    unittest.main()
