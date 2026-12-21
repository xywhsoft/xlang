"""Check the SDK inputs required by the isolated XRT example runner."""

import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xrt_examples import check_kit_lessons, copy_kit, digest, stage_toolchain


class ToolchainStagingTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.xl = root / "sdk/xl"
        self.runtime = root / "test"
        self.include = self.xl.parent / "include"
        self.include.mkdir(parents=True)
        self.runtime.mkdir()
        self.xl.write_bytes(b"compiler")
        self.headers = ("xrt.h", "xl_foreign_net.h", "xl_foreign_error.h")
        for name in self.headers:
            (self.include / name).write_bytes(name.encode("ascii"))

    def test_compiler_headers_in_input_report(self):
        (self.include / "unrelated.h").write_bytes(b"other")
        tools = stage_toolchain(self.xl, self.runtime)
        self.assertEqual(set(tools), {"xl", *("include/" + n for n in self.headers)})
        for key, value in tools.items():
            self.assertEqual(value, digest(self.xl.parent / key))
            self.assertEqual(value, digest(self.runtime / key))
        self.assertFalse((self.runtime / "include/unrelated.h").exists())

    def test_incomplete_sdk_fails_before_staging(self):
        (self.include / "xl_foreign_error.h").unlink()
        with self.assertRaisesRegex(ValueError, r"xl_foreign_error\.h"):
            stage_toolchain(self.xl, self.runtime)
        self.assertEqual(list(self.runtime.iterdir()), [])

    def test_kit_checks_sdk_and_copies_exact_files(self):
        from eco_packages import digest as tree_hash

        kit = self.runtime / "kit"
        src = kit / "runtime"
        target = self.runtime / ("win_x64" if os.name == "nt" else "linux_x64")
        header = self.include / "xrt.h"
        doc = src / "examples/README.md"
        doc.parent.mkdir(parents=True)
        doc.write_bytes(b"guide")
        package = src / "extlibs/xwork"
        package.mkdir(parents=True)
        library = package / "lib.so"
        archive = package / "lib.a"
        library.write_bytes(b"shared")
        archive.write_bytes(b"static")
        info = dict(sdkXrtHeaderSha256=digest(header), platform=target.name,
                    shared=dict(file=library.name, sha256=digest(library)),
                    static=dict(file=archive.name, sha256=digest(archive)))
        inputs = dict(revision="1", products={"xwork": {}})
        data = dict(revision="1", packages={"xwork": dict(sha256=tree_hash(package), native=info)},
                    runtimeSha256=tree_hash(src))
        (kit / "report.json").write_text(json.dumps(data), encoding="utf8")
        wrong = self.include / "xl_foreign_net.h"
        self.assertRaisesRegex(ValueError, "SDK", copy_kit, kit, target, inputs, wrong)
        archive.write_bytes(b"changed")
        self.assertRaisesRegex(ValueError, "differs", copy_kit, kit, target, inputs, header)
        self.assertFalse(target.exists())
        archive.write_bytes(b"static")
        self.assertEqual(copy_kit(kit, target, inputs, header), data)
        self.assertEqual(tree_hash(target), tree_hash(src))

    def test_lessons_match_both_mqtt_directories_and_tls_fixture(self):
        with patch("check_xrt_examples.ROOT", self.runtime), \
             patch("check_xrt_examples.BINDINGS", self.runtime / "bindings"):
            pkg = self.runtime / "out/xmqtt"
            sources = ["bindings/xmqtt/examples/plain.xl", "bindings/xmqtt/hosted/examples/message.xl",
                       "examples/learn/stdlib/21-tls/tls_lesson_identity.xl"]
            paths = []
            for key in sources:
                original = self.runtime / key
                original.parent.mkdir(parents=True)
                original.write_bytes(b"test\r\n")
                path = pkg / "examples" / original.name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"test\n")
                paths.append(path)
            row = dict(native=True, examples=3)
            check_kit_lessons(pkg, paths, row)
            self.assertRaisesRegex(ValueError, "incomplete", check_kit_lessons, pkg, paths[:-1], row)
            paths[1].write_bytes(b"stale")
            self.assertRaisesRegex(ValueError, "stale", check_kit_lessons, pkg, paths, row)


if __name__ == "__main__":
    unittest.main()
