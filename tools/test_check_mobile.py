"""Check mobile validation isolation, output selection and prompt cleanup."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import check_mobile as mobile


class CaseWorkspace(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name).resolve()
        self.previous = self.root / "existing.apk"
        self.previous.write_bytes(b"keep")
        self.out = self.root / "reports"

    def build(self, folder):
        folder.mkdir()
        (folder / "app.apk").write_bytes(b"example")
        (folder / "cache").mkdir()
        (folder / "cache/package.zip").touch()
        (folder / "test.o").touch()
        self.folder = folder

    def assert_clean(self, *reports):
        self.assertFalse(self.folder.parent.exists())
        self.assertEqual(self.previous.read_bytes(), b"keep")
        self.assertCountEqual([p.name for p in self.out.iterdir()], reports)

    def test_report_only_after_cleanup(self):
        self.out.mkdir()
        mobile.verify_case(self.out, "assets", self.build)
        self.assert_clean("assets.json")
        report = json.loads((self.out / "assets.json").read_bytes())
        self.assertEqual(report["sha256"], {"app.apk": hashlib.sha256(b"example").hexdigest()})

    def test_failure_and_interruption(self):
        self.out.mkdir()
        for failure in (RuntimeError, KeyboardInterrupt):
            def stop(folder):
                self.build(folder)
                raise failure

            with self.assertRaises(failure):
                mobile.verify_case(self.out, "picker", stop)
            self.assert_clean()

    def test_report_write_error(self):
        (self.out / "assets.json").mkdir(parents=True)
        with self.assertRaises(OSError):
            mobile.verify_case(self.out, "assets", self.build)
        self.assert_clean("assets.json")

    def test_linux_guest_uses_live_binaries_once(self):
        def build(sdk, folder, target):
            self.assertEqual(target, "linux_x64")
            self.build(folder)
            (folder / "smoke").touch()

        def boot(vm, folder):
            self.assertTrue((folder / "smoke").exists())
            (folder / "guest.log").write_bytes(b"MOBILE_EXIT=0")

        argv = ["mobile", "--vm", str(self.root), "--output", str(self.out),
                "--case", "linux_x64", "--case", "linux_x64"]
        with patch.object(sys, "argv", argv), patch.object(mobile, "build_native", build), \
             patch.object(mobile, "guest", side_effect=boot) as guest, \
             patch.object(mobile, "android_apk") as apk:
            mobile.main()
            guest.assert_called_once()
            apk.assert_not_called()
        self.assert_clean("linux_x64.json")
        self.assertIn("guest.log", json.loads((self.out / "linux_x64.json").read_bytes())["sha256"])

    def test_timeout_releases_workspace(self):
        self.out.mkdir()

        def block(folder):
            self.build(folder)
            mobile.run(folder / "timeout.log", sys.executable, "-c", "import time; time.sleep(90)",
                       timeout=0.25)

        with self.assertRaises(subprocess.TimeoutExpired):
            mobile.verify_case(self.out, "android_arm64", block)
        self.assert_clean()

    def test_log_and_marker_check(self):
        folder = self.root / "case"
        folder.mkdir()
        log = folder / "marker.log"
        args = (sys.executable, "-c", "print('MOBILE_OK')")
        self.assertEqual(mobile.run(log, *args, expected="MOBILE_OK"), "MOBILE_OK\n")
        with self.assertRaisesRegex(RuntimeError, "MOBILE_OK"):
            mobile.run(log, *args, expected="MOBILE_ASSETS_OK")

    def test_offline_package_calls_and_private_environment(self):
        folder = self.root / "android"
        original = {k: os.environ.get(k) for k in ("TMPDIR", "TEMP", "TMP", "XLPM_CACHE")}
        with patch.object(mobile, "run_command") as command:
            mobile.build_native(self.root, folder, "android_arm64")
        add, restore, check = command.call_args_list
        self.assertIn("--offline", add.args)
        self.assertIn("--offline", restore.args)
        self.assertIn("--locked", restore.args)
        for call in (add, restore, check):
            env = call.kwargs["extra_env"]
            for name in original:
                self.assertEqual(os.environ.get(name), original[name])
                self.assertEqual(Path(env[name]).parent, folder)
            self.assertNotEqual(env["XLPM_CACHE"], env["TMP"])


if __name__ == "__main__":
    unittest.main()
