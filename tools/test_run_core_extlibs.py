"""Test package selection and cleanup in the temporary Windows script runner."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import run_core_extlibs as runner
from check_ml_extlibs import sha, tree
from stage_core_extlibs import MANIFEST


class RunTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        root = Path(scratch.name).resolve()
        self.repo = root / "repo"
        self.store = root / "store"
        self.store.mkdir()
        self.script = root / "input file.xl"
        self.script.write_text("import top\n", encoding="utf-8")
        (self.repo / "docs").mkdir(parents=True)
        (self.repo / "docs/extlib-core-progress.md").write_text("", encoding="utf-8")
        self.index = {}
        self.package("top", ["inner"])
        self.package("inner", [])
        for name, value in (("ROOT", self.repo), ("WINDOWS", True)):
            self.enterContext(patch.object(runner, name, value))
        self.enterContext(patch.object(runner, "inventory", return_value=(["top", "inner", "other"], ())))
        self.enterContext(patch.object(runner, "reports", return_value=self.index))
        self.check = self.enterContext(patch.object(runner, "check_sources"))
        self.launch = self.enterContext(patch.object(runner.subprocess, "run"))

    def package(self, name, dependencies):
        path = self.repo / "lib/bindings" / name
        path.mkdir(parents=True)
        manifest = path / MANIFEST
        manifest.write_text(json.dumps({"name": name, "dependencies": [{"name": n} for n in dependencies]}),
                            encoding="utf-8")
        archive = self.store / "new.zip"
        with zipfile.ZipFile(archive, "w") as output:
            output.write(manifest, f"extlibs/{name}/{MANIFEST}")
        digest = sha(archive)
        archive.rename(self.store / (digest + ".zip"))
        data = {"sources": tree(path), "archiveSha256": digest}
        self.index[name] = [("receipt.json", {"installed": False, "checks": ["check", "JIT", "AOT"]}, data)]

    def tearDown(self):
        self.assertEqual(list(self.store.glob(".try-*")), [])
        self.assertEqual(len(list(self.store.glob("*.zip"))), 2)
        self.assertTrue(self.script.is_file())

    def test_exact_dependencies_arguments_and_exit_code(self):
        def launch(cmd, *, cwd, env):
            self.assertEqual(cmd, [runner.XL, "run", self.script, "--", "南 站", "--flag"])
            self.assertEqual(cwd, Path.cwd())
            path = Path(env["XLANG_PACKAGE_PATH"])
            self.assertEqual(path.parent.parent, self.store)
            self.assertEqual(set(p.name for p in path.iterdir()), {"top", "inner"})
            self.assertEqual(Path(env["TEMP"]), path.parent)
            self.assertEqual(os.environ["XLANG_PACKAGE_PATH"], "old")
            self.assertEqual(self.check.call_args.args[3], {"top"})
            self.assertEqual(self.check.call_args.kwargs["cwd"], cwd)
            return subprocess.CompletedProcess(cmd, 17)

        self.launch.side_effect = launch
        args = ["run_core_extlibs.py", "--store", str(self.store), "--packages", "top",
                str(self.script), "--", "南 站", "--flag"]
        with patch.object(sys, "argv", args), patch.dict(os.environ, XLANG_PACKAGE_PATH="old"):
            self.assertEqual(runner.main(), 17)
            self.assertEqual(os.environ["XLANG_PACKAGE_PATH"], "old")

    def test_wrong_import_rejected_before_run(self):
        self.check.side_effect = ValueError("wrong package")
        with self.assertRaisesRegex(ValueError, "wrong package"):
            runner.run_script(self.store, {"top"}, self.script, [])
        self.launch.assert_not_called()

    def test_changed_dependency_and_unknown_package(self):
        with self.assertRaisesRegex(ValueError, "Unknown core"):
            runner.run_script(self.store, {"other/../top"}, self.script, [])
        (self.repo / "lib/bindings/inner/new.xl").write_bytes(b"unverified")
        with self.assertRaisesRegex(ValueError, "inner: expected one report"):
            runner.run_script(self.store, {"top"}, self.script, [])
        self.check.assert_not_called()
        self.launch.assert_not_called()

    def test_tampered_zip(self):
        digest = self.index["inner"][0][2]["archiveSha256"]
        (self.store / (digest + ".zip")).write_bytes(b"not the original archive")
        with self.assertRaisesRegex(ValueError, "inner: changed archive"):
            runner.run_script(self.store, {"top"}, self.script, [])
        self.launch.assert_not_called()

    def test_interrupt(self):
        self.launch.side_effect = KeyboardInterrupt
        with self.assertRaises(KeyboardInterrupt):
            runner.run_script(self.store, {"top"}, self.script, [])


if __name__ == "__main__":
    unittest.main()
