"""Regression checks for private SDK drift and native archive compatibility."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from stage_xhttp_native import compile_adapters
from stage_xrt_sdk_headers import stage
import xrt_native_archive as archive


class NativeInputs(unittest.TestCase):
    def setUp(self):
        sandbox = tempfile.TemporaryDirectory()
        self.addCleanup(sandbox.cleanup)
        self.root = Path(sandbox.name).resolve()
        lib = self.root / "lib/xrt"
        lib.mkdir(parents=True)
        self.sdk = self.root / "include"
        self.sdk.mkdir()
        self.decl = self.sdk / "xrt_decl.h"
        self.decl.write_bytes(b"declarations")
        (lib / "xrt.h").write_bytes(b"implementation")
        lock = {s: {"sha256": hashlib.sha256(s.encode()).hexdigest()}
                for s in ("declarations", "implementation")}
        (lib / "xrt.snapshot.json").write_text(json.dumps(lock))

    def test_private_headers(self):
        self.assertEqual(stage(self.sdk, root=self.root), 0)
        self.assertEqual(list(self.sdk.iterdir()), [self.decl])
        paths = [self.sdk / f for f in ("__xl_runtime/xrt.h", "__xl_runtime/xrt_decl.h",
                                        "__xl_compiler/include/xrt_decl.h")]
        for path in paths:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"old")
        with self.assertRaisesRegex(ValueError, "stale private"):
            stage(self.sdk, root=self.root, check=True)
        with self.assertRaisesRegex(ValueError, "matching public"):
            compile_adapters(self.sdk, self.root, {}, [], [])
        self.decl.write_bytes(b"wrong")
        with self.assertRaisesRegex(ValueError, "snapshot"):
            stage(self.sdk, root=self.root)
        self.assertEqual([p.read_bytes() for p in paths], [b"old"] * 3)
        self.decl.write_bytes(b"declarations")
        self.assertEqual(stage(self.sdk, root=self.root), 3)
        self.assertEqual([p.read_bytes() for p in paths], [b"implementation"] + [b"declarations"] * 2)
        self.assertEqual(stage(self.sdk, root=self.root, check=True), 0)

    def test_refresh_only_installed_callback_and_acme_abi_headers(self):
        runtime = self.root / "src/runtime"
        runtime.mkdir(parents=True)
        names = ("xl6_sync_callback.h", "xl6_xacme_abi.h")
        stale = {}
        for name in names:
            for prefix in ("", "__xl_runtime", "__xl_compiler/src/runtime"):
                path = self.sdk / prefix / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"old")
                stale[path] = name.encode()
        (runtime / names[0]).write_bytes(names[0].encode())
        with self.assertRaises(FileNotFoundError):
            stage(self.sdk, root=self.root)
        (runtime / names[1]).write_bytes(names[1].encode())
        with self.assertRaisesRegex(ValueError, "xl6_sync_callback"):
            stage(self.sdk, root=self.root, check=True)
        self.assertTrue(all(path.read_bytes() == b"old" for path in stale))
        self.assertEqual(stage(self.sdk, root=self.root), 6)
        self.assertEqual({path: path.read_bytes() for path in stale}, stale)
        self.assertEqual(stage(self.sdk, root=self.root, check=True), 0)
        flat = self.sdk / names[0]
        flat.unlink()
        self.assertEqual(stage(self.sdk, root=self.root), 0)
        self.assertFalse(flat.exists())

    def test_archive_guards(self):
        obj = self.root / "one.o"
        with self.assertRaisesRegex(ValueError, "duplicate"):
            archive.native_archive(self.root, {}, "lib.a", obj, self.root / "sub/one.o")
        header = archive.BIGOBJ + bytes(4) + archive.CLASS_ID + bytes(16)
        for tail in (b"", bytes(12), (32768).to_bytes(4, "little") + bytes(8)):
            obj.write_bytes(header + tail)
            with self.assertRaisesRegex(ValueError, "standard COFF"):
                archive.native_archive(self.root, {}, "lib.a", obj)
        obj.write_bytes(b"\x7fELF" + bytes(60))
        with patch.object(archive, "run") as run:
            archive.native_archive(self.root, {}, "lib.a", obj, flags="rcsD")
            run.assert_called_once_with(["ar", "rcsD", "lib.a", obj], self.root, {})

    @unittest.skipUnless(os.name == "nt" and all(shutil.which(exe) for exe in
                         ("gcc", "objcopy", "nm", "ar")), "requires MinGW")
    def test_mingw_bigobj(self):
        if not subprocess.check_output(["gcc", "-dumpmachine"]).startswith(b"x86_64"):
            self.skipTest("requires x86_64 MinGW")
        src = self.root / "tiny.c"
        obj = src.with_suffix(".o")
        lib = self.root / "tiny.a"
        src.write_text("int answer(void) { return 42; }\n")
        subprocess.run(["gcc", "-Wa,-mbig-obj", "-c", src, "-o", obj], check=True)
        before = obj.read_bytes()
        self.assertEqual(before[:8], archive.BIGOBJ)
        archive.native_archive(self.root, os.environ.copy(), lib, obj)
        self.assertEqual(obj.read_bytes(), before)
        member = subprocess.check_output(["ar", "p", lib, obj.name])
        self.assertEqual(member[:2], b"\x64\x86")
        self.assertIn(b"answer", subprocess.check_output(["nm", "-g", lib]))


if __name__ == "__main__":
    unittest.main()
