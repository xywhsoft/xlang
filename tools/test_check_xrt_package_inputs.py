import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xrt_package_inputs import checkpoint, dependencies, member, resident


class PackageInputs(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def test_member(self):
        (self.root / "src").mkdir()
        (self.root / "src/core.xl").write_bytes(b"")
        self.assertEqual(member(self.root, "src/core.xl"), self.root / "src/core.xl")
        for key in ("", "src/../src/core.xl", "/src", "D:src", "src", "src//core.xl", "src\\core.xl", "missing"):
            with self.subTest(key=key), self.assertRaises(ValueError):
                member(self.root, key)

    def test_peer(self):
        a = dict(name="a", version="1", abiVersion="1")
        b = dict(name="b", version="2", abiVersion="1")
        packages = {"a": dict(a, dependencies=[b]), "b": dict(b, dependencies=[])}
        self.assertEqual(dependencies(packages), {"a": {"b"}, "b": set()})
        for specs in ([dict(b, version="3")], [dict(b, abiVersion="0")], [b, b], [dict(b, name="c")]):
            with self.subTest(specs=specs), self.assertRaises(ValueError):
                dependencies(dict(packages, a=dict(a, dependencies=specs)))
        with self.assertRaisesRegex(ValueError, "cyclic"):
            dependencies(dict(packages, b=dict(b, dependencies=[a])))

    def checkpoint_inputs(self):
        files, blobs = {}, {}
        for key in ("journal_slot.h", "store_compact_online.h"):
            data = key.encode()
            path = "extlibs/xmqtt/examples/common/" + key
            files[key] = {"path": path, "sha256": hashlib.sha256(data).hexdigest()}
            blobs[path] = data
            (self.root / key).write_bytes(data)
        (self.root / "checkpoint-examples.json").write_text(json.dumps(dict(revision="new", files=files)))
        return blobs

    def test_stale_revision(self):
        self.checkpoint_inputs()
        with self.assertRaisesRegex(ValueError, "stale XMQTT"):
            checkpoint(self.root, None, "old")

    @patch("check_xrt_package_inputs.read_blobs")
    def test_checkpoint_inputs(self, fetch):
        blobs = self.checkpoint_inputs()
        fetch.return_value = dict(blobs)
        self.assertEqual(len(checkpoint(self.root, None, "new")), 2)
        fetch.return_value[next(iter(blobs))] = b"changed"
        with self.assertRaisesRegex(ValueError, "checkpoint differs"):
            checkpoint(self.root, None, "new")
        fetch.return_value = blobs
        (self.root / "journal_slot.h").write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "checkpoint differs"):
            checkpoint(self.root, None, "new")

    def test_resident_package(self):
        (self.root / "upstream").mkdir()
        resources = []
        for key in ("xacme.h", "xacme_decl.h", "host-features.h", "host-wait.h", "xl6_xacme.c.o"):
            src = self.root / key
            src.write_bytes(key.encode())
            if key.endswith(".h"):
                (self.root / "upstream" / key).write_bytes(src.read_bytes())
                virtual = "__xl_compiler/lib/bindings/xacme/upstream/" + key
            else:
                virtual = "__xl_objects/static-compiler/src/runtime/" + key
            resources.append(dict(virtual=virtual, source=str(src), sha256=hashlib.sha256(src.read_bytes()).hexdigest()))
        stamp = self.root / "stamp.json"
        for group in (resources[:-1], resources * 2, resources):
            stamp.write_text(json.dumps({"resources": group}))
            if group != resources:
                with self.assertRaises(ValueError):
                    resident(stamp, self.root)
        self.assertEqual(len(resident(stamp, self.root)), 5)
        (self.root / "upstream/xacme.h").write_bytes(b"stale")
        with self.assertRaisesRegex(ValueError, "differs from package"):
            resident(stamp, self.root)


if __name__ == "__main__":
    unittest.main()
