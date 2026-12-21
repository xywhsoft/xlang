"""Validate provider selection and packaging without invoking a compiler."""

import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import stage_xrt_distribution as kit
import stage_xrt_providers as native


class ProviderTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.sdk = self.root / "sdk"
        self.sdk.mkdir()
        (self.sdk / "xrt.h").write_bytes(b"header")
        self.header = kit.digest(self.sdk / "xrt.h")
        self.platform = "win_x64" if os.name == "nt" else "linux_x64"

    def fixture(self, name="xwork"):
        self.package = self.root / name
        self.variant = self.package / "native/static/xlang.package.json"
        self.variant.parent.mkdir(parents=True)
        self.archive = self.variant.parent / "work.a"
        self.image = self.package / "native/work.so"
        self.main = self.package / "xlang.package.json"
        self.source = dict(name=name, version="1", abiVersion="1", dependencies=[])
        self.fixture_bytes()
        self.save()

    def save(self):
        d = dict(platform=self.platform, version="1", linkage="dynamic", singleton=True,
                 loadName=self.image.name, sha256=kit.digest(self.image),
                 variants={"static": "native/static/xlang.package.json"})
        s = dict(platform=self.platform, version="1", linkage="static", sha256=kit.digest(self.archive))
        kit.save(self.main, dict(self.source, native=d, links=[], loadlibs=["native/work.so"]))
        kit.save(self.variant, dict(self.source, native=s, links=["./work.a"]))
        self.build = dict(platform=self.platform, sdkSha256=self.header,
                          manifestSha256=kit.digest(self.main), imageSha256=d["sha256"],
                          variantManifestSha256=kit.digest(self.variant), archiveSha256=s["sha256"])

    def verify(self):
        return native.verify(self.package, self.source, self.header, self.build)

    def test_variants_match_build_and_sdk(self):
        self.fixture()
        self.assertEqual(self.verify()["static"]["file"], "native/static/work.a")
        for key in self.build:
            with self.subTest(key=key), patch.dict(self.build, {key: "wrong"}):
                self.assertRaises(ValueError, self.verify)
        for path in (self.archive, self.image):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "binary mismatch"):
                path.write_bytes(b"other")
                self.verify()
            self.fixture_bytes()

    def fixture_bytes(self):
        self.archive.write_bytes(b"archive")
        self.image.write_bytes(b"library")

    def test_variant_cannot_select_unrelated_file_or_dependency(self):
        self.fixture()
        data = native.read(self.variant)
        (self.package / "other.a").write_bytes(self.archive.read_bytes())
        for change in (dict(links=["../../other.a"]), dict(dependencies=[{"name": "xjwt"}]),
                       dict(version="2"), dict(abiVersion="2")):
            with self.subTest(change=change), self.assertRaises(ValueError):
                kit.save(self.variant, dict(data, **change))
                self.build["variantManifestSha256"] = kit.digest(self.variant)
                self.verify()

    def test_specialized_builders(self):
        def command(name):
            return [str(arg) for arg in native.builder(name, "xrt", self.sdk, "packages", "out", "clang")]

        self.assertIn("--with-static", command("xjwt"))
        self.assertIn("--source-adapters", command("xhttp"))
        self.assertNotIn("--source-adapters", command("xhttp-server"))
        self.assertEqual(command("xws-group")[-2:], ["--product", "xws-group"])
        self.assertEqual(command("xmqtt")[-2:], ["--static-clang", "clang"])
        self.assertIn("--host-include", command("xwork"))

    def test_wrong_mode_or_in_place_build_is_rejected(self):
        for args in ({"mqtt_sdk": self.sdk, "native_sdk": self.sdk},
                     {"native_sdk": self.sdk}):
            with self.assertRaises(ValueError):
                kit.assemble(self.root / "xrt", self.sdk / "out", **args)

    def test_native_build_failure_keeps_output_unpublished(self):
        products = dict.fromkeys(kit.XRT_BINDINGS)
        dest = self.root / "kit"
        with patch.object(kit, "audit", return_value={"products": products}), \
             patch.object(kit, "source_package", return_value={}) as resident, \
             patch.object(native, "build_all", side_effect=RuntimeError("failed")):
            with self.assertRaisesRegex(RuntimeError, "failed"):
                kit.assemble(self.root / "xrt", dest, native_sdk=self.sdk)
        self.assertEqual(resident.call_args.args[0], "xacme")
        self.assertEqual(list(self.root.iterdir()), [self.sdk])


if __name__ == "__main__":
    unittest.main()
