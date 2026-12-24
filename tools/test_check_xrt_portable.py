"""Cross-check both XRT archive formats with a resident package and one native package."""

import hashlib
import io
import json
from pathlib import Path
import tarfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

import check_xrt_portable as portable
from eco_packages import digest


class PortableTreeTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.runtime = self.root / "kit"
        self.package = self.runtime / "extlibs/xa"
        self.static = self.package / "native/static"
        self.static.mkdir(parents=True)
        acme = self.runtime / "extlibs/xacme"
        acme.mkdir()
        (acme / "xlang.package.json").write_bytes(b'{"name":"xacme"}')
        (self.runtime / "examples").mkdir()
        (self.runtime / "examples/README.md").write_bytes(b"guide")
        (self.package / "native/libxa.so").write_bytes(b"dynamic")
        (self.static / "libxa.a").write_bytes(b"static")
        for kind, folder in (("static", self.static), ("dynamic", self.package)):
            native = dict(platform="linux_x64", version="1", linkage=kind,
                          sha256=hashlib.sha256(kind.encode()).hexdigest())
            if kind == "dynamic":
                native.update(loadName="libxa.so", variants={"static": "native/static/xlang.package.json"})
            manifest = dict(name="xa", version="1", abiVersion="1", dependencies=[], native=native,
                            links=["./libxa.a"] if kind == "static" else [],
                            loadlibs=["../xb/native/libxb.so", "native/libxa.so"] if kind == "dynamic" else [])
            (folder / "xlang.package.json").write_text(json.dumps(manifest), encoding="utf8")
        self.expected = digest(self.runtime)
        bindings = patch.object(portable, "XRT_BINDINGS", ("xa", "xacme"))
        bindings.start()
        self.addCleanup(bindings.stop)

    def archive(self, as_zip=False, extra=None):
        path = self.root / ("test.zip" if as_zip else "test.tar.gz")
        if as_zip:
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr("kit/xl", b"cli")
                for file in self.runtime.rglob("*"):
                    if file.is_file():
                        archive.write(file, file.relative_to(self.root).as_posix())
        else:
            with tarfile.open(path, "w:gz") as archive:
                archive.add(self.runtime, arcname="kit")
                if extra:
                    archive.addfile(tarfile.TarInfo(extra), io.BytesIO())
        return path

    def test_same_tree_in_both_formats(self):
        for kind in (False, True):
            result = portable.check_tree(self.archive(kind), "kit/", "linux_x64", self.expected)
            self.assertEqual((result["packages"], result["staticVariants"], result["files"]), (2, 1, 6))

    def test_wrong_platform_and_missing_variant(self):
        with self.assertRaisesRegex(ValueError, "dynamic provider"):
            portable.check_tree(self.archive(), "kit", "win_x64", self.expected)
        (self.static / "xlang.package.json").unlink()
        with self.assertRaisesRegex(ValueError, "inventory"):
            portable.check_tree(self.archive(), "kit", "linux_x64", digest(self.runtime))

    def test_independent_tree_and_provider_digests(self):
        (self.static / "libxa.a").write_bytes(b"changed")
        archive = self.archive(True)
        with self.assertRaisesRegex(ValueError, "differ"):
            portable.check_tree(archive, "kit", "linux_x64", self.expected)
        with self.assertRaisesRegex(ValueError, "static provider"):
            portable.check_tree(archive, "kit", "linux_x64", digest(self.runtime))

    def test_duplicate_and_ambiguous_paths(self):
        for name in ("kit/examples/README.md", "kit/extlibs/../examples/extra.xl"):
            with self.assertRaisesRegex(ValueError, "duplicate or noncanonical"):
                portable.check_tree(self.archive(extra=name), "kit", "linux_x64", self.expected)


if __name__ == "__main__":
    unittest.main()
