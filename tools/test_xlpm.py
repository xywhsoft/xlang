"""Smoke-test the installed xlpm command without using network or installed packages."""
import json
import os
from pathlib import Path
import subprocess
import shutil
import tempfile
import unittest

from runtime_layout import runtime_directory


XL = runtime_directory(Path(__file__).resolve().parents[1]) / ("xl.exe" if os.name == "nt" else "xl")


class PackageCommands(unittest.TestCase):
    def test_project_restore_and_run(self):
        target = "win_x64" if os.name == "nt" else "linux_x64"
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            app = base / "应用"
            app.mkdir()
            env = dict(os.environ, XLPM_CACHE=str(base / "empty"))

            def run(*args, cwd=app, success=True):
                r = subprocess.run([XL, *args], cwd=cwd, env=env, capture_output=True, timeout=120)
                self.assertEqual(r.returncode == 0, success, (args, r.stderr[:512], r.stdout[:512]))
                return r.stdout

            project = app / "demo.xlp"
            project.write_text(json.dumps({"format": "xlang-project-1", "kind": "exe", "entry": "main.xl",
                                           "resources": [], "cSources": [], "custom": 7}), encoding="utf8")
            (app / "main.xl").write_text("import aurora.wave as wave\nprintln(wave.answer())\n", encoding="utf8")
            run("pm", "init", "aurora.wave", cwd=base)
            run("pm", "pack", "aurora.wave", cwd=base)
            package = base / "aurora.wave-0.1.0.xlpkg"
            run("pm", "add", package, "--dry-run")
            self.assertNotIn("packageReferences", json.loads(project.read_bytes()))
            run("pm", "add", package)
            self.assertEqual(json.loads(project.read_bytes())["custom"], 7)
            run("pm", "add", "aurora.wave@>=0.1.0 <0.2.0", "--source", base)
            direct = json.loads(project.read_bytes())["packageReferences"][0]
            self.assertEqual(direct["version"], ">=0.1.0 <0.2.0")
            locked = json.loads((app / "demo.xlp.lock.json").read_bytes())
            self.assertEqual(locked["targets"][target]["aurora.wave"]["version"], "0.1.0")
            self.assertEqual(run("run", "demo.xlp").strip(), b"42")
            snapshot = base / "request.xlp"
            captured = dict(json.loads(project.read_bytes()), entry=str(app / "main.xl"))
            snapshot.write_text(json.dumps(captured, ensure_ascii=False), encoding="utf8")
            run("check", snapshot, "--pm-project", project)
            run("check", "main.xl", "--pm-project", project)
            captured["packageReferences"] = []
            snapshot.write_text(json.dumps(captured, ensure_ascii=False), encoding="utf8")
            run("check", snapshot, "--pm-project", project, success=False)
            lock = app / "demo.xlp.lock.json"
            before = lock.read_bytes()
            run("pm", "export", "--out", "deps.xlbundle")
            location = app / ".xlang/pm/demo.xlp" / target
            (location / "aurora.wave/src/api.xl").write_text("edited", encoding="utf8")
            run("check", "demo.xlp", success=False)
            shutil.rmtree(location)
            env["XLPM_CACHE"] = str(base / "different")
            run("pm", "restore", "--locked", "--offline", "--from", "deps.xlbundle")
            self.assertEqual(lock.read_bytes(), before)
            run("check", "demo.xlp")
            run("pm", "restore", "--offline", "--target", "android_arm64")
            run("pm", "remove", "aurora.wave")
            self.assertFalse(lock.exists())
            self.assertEqual(json.loads(project.read_bytes())["packageReferences"], [])

    @unittest.skipUnless((XL.parent/"toolchains/packages/common/zip").is_dir(), "portable SDK required")
    def test_sdk_graph(self):
        with tempfile.TemporaryDirectory() as tmp:
            project = Path(tmp) / "demo.xlp"
            project.write_text('{"format":"xlang-project-1","entry":"main.xl","kind":"exe"}', encoding="utf8")
            for target in ("win_x64", "linux_x64", "android_arm64"):
                args = ["pm", "add", "zip", "--project", str(project), "--source", "sdk", "--dry-run",
                        "--target", target, "--offline", "--json"]
                report = json.loads(self.invoke(*args))
                self.assertEqual(set(report["data"]["targets"][target]), {"zip", "_libzip", "_zlib"})

    def invoke(self, *args, success=True):
        result = subprocess.run([XL, *args], capture_output=True, timeout=30)
        self.assertEqual(result.returncode == 0, success, (result.stderr + result.stdout)[:1024])
        return result.stdout if success else result.stderr

    def test_help_and_errors(self):
        for command in [("--help",), ("pm",), ("pm", "--help"), ("pm", "-h")]:
            out = self.invoke(*command)
            self.assertIn(b"xl pm explain", out)
            self.assertNotIn(b"xl pkg explain", out)
        for args in [("explain",), ("explain", "bad/name"), ("unknown", "example")]:
            self.assertIn(b"xl pm explain", self.invoke("pm", *args, success=False))

    def test_local_package_and_legacy_alias(self):
        with tempfile.TemporaryDirectory() as tmp:
            package = Path(tmp) / "sample"
            package.mkdir()
            (package / "api.xl").write_text(
                "export func sampleValue() as int\n    return 42\nend\n", encoding="utf8")
            manifest = package / "xlang.package.json"
            manifest.write_text(json.dumps({
                "format": "xlang-package-1", "name": "sample", "version": "1.0.0",
                "abiVersion": "1", "artifact": {"kind": "source", "xlSources": ["api.xl"]},
            }), encoding="utf8")
            for command in ("pm", "pkg"):
                report = json.loads(self.invoke(command, "explain", "sample", "--extlibs", tmp))
                self.assertTrue(report["ok"])
                paths = {Path(f["path"]) for f in report["sourceReport"]["files"]}
                self.assertIn(manifest, paths)


if __name__ == "__main__":
    unittest.main()
