"""Tests for locked target packages. No compiler, network or system library is needed."""
import tempfile
from pathlib import Path
import unittest
from unittest.mock import patch

from check_eco_native import check_plan
from eco_inventory import MANIFEST, inventory, sha
from eco_native import TRIPLES, UPSTREAM, install, library_name, snapshot, source_archive, verify
from eco_packages import write_lock


class NativePackages(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.source = self.root / "source"
        self.sdk = self.root / "sdk"
        self.targets = self.sdk / "toolchains/targets"
        for target in TRIPLES:
            for name in UPSTREAM:
                folder = self.source / target / "extlibs" / name
                path = "native/" + library_name(name, target)
                lib = folder / path
                lib.parent.mkdir(parents=True)
                lib.write_bytes(target.encode())
                (folder / "notices").mkdir()
                (folder / "notices/LICENSE").write_text("test")
                write_lock(folder / MANIFEST, dict(name=name, version="1", abiVersion="1", artifact={},
                           links=[path], loadlibs=[] if target == "win_x64" else [path],
                           native=dict(platform=target, loadName=lib.name, sha256=sha(lib))))
        fake = patch("eco_native.inspect_library")
        fake.start()
        self.addCleanup(fake.stop)
        self.lock = snapshot(self.source)

    def test_preflight_prevents_partial_install(self):
        other = self.targets / "android_arm64/extlibs/yaml"
        other.mkdir(parents=True)
        (other / "keep").write_text("local")
        with self.assertRaisesRegex(ValueError, "refusing to replace"):
            install(self.source, self.sdk, self.lock)
        self.assertEqual((other / "keep").read_text(), "local")
        self.assertFalse((self.targets / "win_x64/extlibs/yaml").exists())

    def test_install_and_verify_variants(self):
        install(self.source, self.sdk, self.lock)
        install(self.source, self.sdk, self.lock)
        with patch("eco_inventory.registry_rows", return_value=[]):
            result = inventory(self.sdk, "gcc", None, 1)
        row = result["packages"]["yaml"]
        self.assertFalse(row["hostPackage"])
        self.assertEqual(set(row["targetVariants"]), set(TRIPLES))
        self.assertEqual(row["installed"], dict.fromkeys(TRIPLES, "target"))
        f = self.targets / "win_x64/extlibs/yaml/notices/LICENSE"
        f.write_text("changed")
        with self.assertRaisesRegex(ValueError, "reviewed lock"):
            verify(self.targets, self.lock)

    def test_reject_changed_library(self):
        binary = self.source / "linux_x64/extlibs/yaml/native/libxlang_yaml.so"
        binary.write_bytes(b"drift")
        with self.assertRaisesRegex(ValueError, "invalid package"):
            install(self.source, self.sdk, self.lock)
        self.assertFalse(self.sdk.exists())

    def test_reject_wrong_plan(self):
        packages = self.source / "linux_x64/extlibs"
        folder = packages / "freetype"
        path = folder / "native/libxlang_freetype.so"
        info = self.lock["packages"]["linux_x64"]["freetype"]
        entry = dict(name="freetype", dir=str(folder), version="1", abiVersion="1")
        plan = dict(packages=[entry], target="linux_x64", backend="clang", triple=TRIPLES["linux_x64"],
                    links=[str(path)], loadlibs=[str(path)])
        self.assertEqual(check_plan(plan, "linux_x64", packages, "freetype", info), path)
        entry["dir"] = str(self.sdk / "extlibs/freetype")
        with self.assertRaisesRegex(ValueError, "wrong native package"):
            check_plan(plan, "linux_x64", packages, "freetype", info)

    def test_untrusted_archive(self):
        (self.root / "libfyaml-v0.9.6.tar.gz").write_bytes(b"not the pinned archive")
        with self.assertRaisesRegex(ValueError, "pinned archive"):
            source_archive("yaml", self.root, False)


if __name__ == "__main__":
    unittest.main()
