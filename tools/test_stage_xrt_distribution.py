"""Check the XRT source kit without requiring an installed compiler."""

from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import stage_xrt_distribution as kit


class KitTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()

    def test_normalized_copy_keeps_pinned_vendor_bytes(self):
        src = self.root / "bindings"
        dest = self.root / "staged"
        package = src / "xmail"
        for key in ("vendor/header.h", "src/message.xl", "examples/message.xl"):
            path = package / key
            path.parent.mkdir(parents=True)
            path.write_bytes(b"fixture\r\n")
        spec = {"sha256": kit.digest(package, binding=True)}

        def copy(name, out):
            return shutil.copytree(src / name, out / name)

        with patch.object(kit, "BINDINGS", src), patch.object(kit, "stage", copy):
            result = kit.source_package("xmail", dest, spec)
        self.assertEqual((dest / "xmail/vendor/header.h").read_bytes(), b"fixture\r\n")
        self.assertEqual((dest / "xmail/src/message.xl").read_bytes(), b"fixture\n")
        self.assertEqual((package / "src/message.xl").read_bytes(), b"fixture\r\n")
        self.assertEqual(result, {"examples": 1, **spec})

    def test_lock_drift_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "lock mismatch"):
            kit.source_package("xjwt", self.root, {"sha256": "0" * 64})
        self.assertFalse((self.root / "xjwt").exists())

    def test_lesson_index_includes_support_file(self):
        source = self.root / "source"
        chapter = source / "extlibs/mail"
        chapter.mkdir(parents=True)
        (chapter / "README.md").write_text("[body](body.xl)", encoding="utf8")
        (chapter / "body.xl").write_bytes(b"example\r\n")
        (chapter / "fixture.xl").write_bytes(b"fixture\r\n")
        row = dict(path="extlibs/mail/body.xl", title="Body", stdout="ok\n",
                   extension=dict(name="xmail", version="1.0.0", abiVersion="1"), files=["fixture.xl"])
        kit.save(source / "catalog.json", dict(schema=1, lessons=[row]))
        dest = self.root / "lessons"
        with patch.object(kit.learning, "SOURCE", source):
            self.assertRaisesRegex(ValueError, "different package", kit.lessons, dest,
                                   {"xmail": dict(version="1.0.0", abi="2")})
            count = kit.lessons(dest, {"xmail": dict(version="1.0.0", abi="1")})
        self.assertEqual(count, 1)
        self.assertEqual((dest / "extlibs/mail/fixture.xl").read_bytes(), b"fixture\n")
        with patch.object(kit.learning, "SOURCE", dest):
            self.assertEqual(kit.learning.load_catalog(), [row])

    def test_refuse_existing_or_nested_output(self):
        source = self.root / "xrt"
        source.mkdir()
        for out in (self.root, source / "kit", kit.ROOT / "release/kit", kit.BINDINGS / "new"):
            with self.subTest(out=out), self.assertRaises(ValueError):
                kit.assemble(source, out)

    def test_native_options_without_matching_inputs(self):
        with self.assertRaisesRegex(ValueError, "requires --mqtt-sdk"):
            kit.assemble(self.root / "xrt", self.root / "kit", static_clang=Path("clang"))
        with self.assertRaisesRegex(ValueError, "outside"):
            kit.assemble(self.root / "xrt", self.root / "sdk/kit", mqtt_sdk=self.root / "sdk")

    def test_native_files_and_sdk_are_rechecked(self):
        package = self.root / "extlibs/xmqtt"
        (package / "examples").mkdir(parents=True)
        (package / "examples/forward.xl").write_bytes(b"demo")
        header = self.root / "xrt.h"
        header.write_bytes(b"core")
        build = {"sdkXrtHeaderSha256": kit.digest(header)}
        for name in ("shared", "static"):
            (package / name).write_bytes(name.encode())
            build[name] = {"file": name, "sha256": kit.digest(package / name)}
        with patch("stage_xmqtt_native.build_variants", return_value=build):
            report = kit.install_mqtt_variants(package, self.root, self.root / "work", None)
            self.assertEqual(report["native"], build)
            self.assertEqual(report["examples"], 1)
            self.assertEqual(report["sha256"], kit.digest(package))
            (package / "shared").write_bytes(b"modified")
            with self.assertRaisesRegex(ValueError, "shared provider"):
                kit.install_mqtt_variants(package, self.root, self.root / "retry", None)
            header.write_bytes(b"other")
            with self.assertRaisesRegex(ValueError, "SDK headers"):
                kit.install_mqtt_variants(package, self.root, self.root / "again", None)

    def test_staging_failure_does_not_publish_partial_kit(self):
        dest = self.root / "partial"
        products = dict.fromkeys(kit.XRT_BINDINGS)
        with patch.object(kit, "audit", return_value={"products": products}), \
             patch.object(kit, "source_package", side_effect=OSError("stopped")):
            self.assertRaisesRegex(OSError, "stopped", kit.assemble, self.root / "xrt", dest)
        self.assertEqual(list(self.root.iterdir()), [])


if __name__ == "__main__":
    unittest.main()
