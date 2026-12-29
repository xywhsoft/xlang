"""Use the adjacent SDK to check real AArch64 SONAMEs and recursive deployment."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace

from build_android_apk import SDK, android_elf, build, mobile_dex, native_bundle, run


class AndroidDelivery(unittest.TestCase):
    def test_compile_timeout(self):
        with self.assertRaisesRegex(ValueError, "positive compile timeout"):
            build(SimpleNamespace(compile_timeout=0))
        with patch("build_android_apk.subprocess.run") as process:
            run("xl", "build", timeout=1800)
            run("aapt", "package")
            self.assertEqual([item.kwargs["timeout"] for item in process.call_args_list], [1800, 600])

    def test_optional_activity(self):
        with tempfile.TemporaryDirectory() as temp:
            tree = Path(temp)
            self.assertIsNone(mobile_dex(dict(packages=[]), tree))
            package = dict(name="mobile", abiVersion="1", dir=temp)
            plan = dict(packages=[package])
            with self.assertRaisesRegex(ValueError, "matching SDK"):
                mobile_dex(plan, tree)
            dex = b"dex\n035\0" + bytes(128)
            runtime = tree / "mobile-v1"
            runtime.mkdir()
            (tree / "native").mkdir()
            (tree / "native/mobile.c").write_bytes(b"native\r\n")
            (runtime / "classes.dex").write_bytes(dex)
            record = dict(format="xlang-mobile-1", dexSha256=hashlib.sha256(dex).hexdigest(),
                          bridgeSha256=hashlib.sha256(b"native\n").hexdigest())
            (runtime / "runtime.json").write_text(json.dumps(record), encoding="utf8")
            self.assertEqual(mobile_dex(plan, tree), dex)
            package["abiVersion"] = "2"
            with self.assertRaisesRegex(ValueError, "ABI"):
                mobile_dex(plan, tree)
            package["abiVersion"] = "1"
            (tree / "native/mobile.c").write_bytes(b"different")
            with self.assertRaisesRegex(ValueError, "native bridge"):
                mobile_dex(plan, tree)
            (runtime / "classes.dex").write_bytes(dex + b"changed")
            with self.assertRaisesRegex(ValueError, "delivery"):
                mobile_dex(plan, tree)

    def test_abi_and_closure(self):
        cc = SDK / "toolchains/llvm/bin" / ("clang.exe" if os.name == "nt" else "clang")
        sysroot = SDK / "toolchains/targets/android_arm64/sysroot"
        if not cc.is_file() or not sysroot.is_dir():
            self.skipTest("Android ARM64 Clang SDK not installed")
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)
            plan = dict(target="android_arm64", activity="native-v1", apiLevel=24,
                        sysroot=str(sysroot), packages=[dict(dir=temp, name="test")])
            manifest = base / "xlang.package.json"
            permission = "android.permission.INTERNET"
            manifest.write_text(json.dumps({"native": {"permissions": [permission]}}), encoding="utf8")

            def library(name, code, *deps):
                path = base / f"lib{name}.so"
                subprocess.run([cc, "--target=aarch64-linux-android24", "--sysroot=" + str(sysroot),
                                "-fuse-ld=lld", "-shared", "-fPIC", "-Wl,-z,max-page-size=16384",
                                "-Wl,-soname," + path.name, "-x", "c", "-", "-x", "none", *deps,
                                "-o", path], input=code.encode(), check=True)
                return path

            leaf = library("leaf", "int value(void){return 42;}")
            middle = library("middle", "int value(void); int answer(void){return value();}", leaf)
            main = library("main", "int answer(void); int run(void){return answer();}", middle)
            self.assertIn("libmiddle.so", android_elf(main)[1])
            with self.assertRaisesRegex(ValueError, "permission"):
                native_bundle(plan, main, sysroot, 24, [], [])
            with self.assertRaisesRegex(ValueError, "minimum API"):
                native_bundle(plan, main, sysroot, 23, [], [permission])
            bundle = native_bundle(plan, main, sysroot, 24, [], [permission])
            self.assertEqual(set(bundle), {"libmain.so", "libmiddle.so", "libleaf.so"})
            leaf.unlink()
            with self.assertRaisesRegex(ValueError, "libleaf.so"):
                native_bundle(plan, main, sysroot, 24, [], [permission])
            leaf.write_bytes(b"not an ELF")
            with self.assertRaisesRegex(ValueError, "ARM64"):
                android_elf(leaf)


if __name__ == "__main__":
    unittest.main()
