"""XRT verification keeps only the report, even with a shared compiler nearby."""

from pathlib import Path
from tempfile import TemporaryDirectory
import json
import os
import subprocess
import unittest
from unittest.mock import patch

import check_xhttp_native as http
import check_xrt_profiles as profiles


class ScratchTests(unittest.TestCase):
    def setUp(self):
        owner = TemporaryDirectory()
        self.addCleanup(owner.cleanup)
        self.base = Path(owner.name).resolve()
        sdk = self.base / "shared"
        self.keep = sdk / "tmp" / "xl6_build_1_2_3" / "data"
        self.keep.parent.mkdir(parents=True)
        self.keep.write_bytes(b"other compilation")
        self.xl = sdk / "xl.exe"
        for file in [self.xl, sdk / "xlc.dll", sdk / "xl.dll"]:
            file.write_bytes(file.name.encode())
        self.parent = self.base / "verification"
        self.out = self.parent / "result"

    def assert_clean(self, report=None):
        self.assertEqual(self.keep.read_bytes(), b"other compilation")
        self.assertEqual(set(self.parent.iterdir()), {self.out} if report else set())
        if report:
            self.assertEqual(list(self.out.iterdir()), [self.out / report])

    def test_existing_directory_is_never_reused(self):
        self.out.mkdir(parents=True)
        note = self.out / "user.txt"
        note.write_bytes(b"keep")
        for action in (lambda: profiles.check(self.xl, self.out),
                       lambda: http.check(self.xl, self.out, 10)):
            with self.assertRaises(FileExistsError):
                action()
            self.assertEqual(note.read_bytes(), b"keep")

    def test_profile_executable_has_its_own_tmp_even_on_interruption(self):
        def simulate(xl, work):
            self.assertEqual(xl.parent, work)
            self.assertEqual(work.parent, self.parent)
            for file in ("xl.exe", "xlc.dll", "xl.dll"):
                self.assertEqual((work / file).read_bytes(), file.encode())
            saved = work / "tmp" / "xl6_build_1_2_3"
            saved.mkdir(parents=True)
            (saved / "unit.o").write_bytes(b"scratch")
            raise KeyboardInterrupt

        with patch.object(profiles, "verify", side_effect=simulate), self.assertRaises(KeyboardInterrupt):
            profiles.check(self.xl, self.out)
        self.assert_clean()

    def test_profile_ignores_unrelated_compiler_directories(self):
        # Even a well-formed name from a different SDK is not ours to relocate.
        def command(args, folder, packages=None):
            if "--help" in args:
                return ""
            return f"temporary files kept: {self.keep.parent}"

        with patch.object(profiles, "run", side_effect=command), \
                self.assertRaisesRegex(ValueError, "unexpected temporary directory"):
            profiles.check(self.xl, self.out)
        self.assert_clean()

    def test_profile_build_error_before_the_temp_path_is_reported(self):
        def command(args, folder, packages=None):
            if "--help" in args:
                return ""
            kept = args[0].parent / "tmp" / "xl6_build_4_5_6"
            kept.mkdir(parents=True)
            (kept / "module.c").write_bytes(b"partial")
            raise subprocess.TimeoutExpired("xl", 1)

        with patch.object(profiles, "run", side_effect=command), self.assertRaises(subprocess.TimeoutExpired):
            profiles.check(self.xl, self.out)
        self.assert_clean()

    def test_profile_success_keeps_only_the_summary(self):
        with patch.object(profiles, "verify", return_value={"cases": []}):
            profiles.check(self.xl, self.out)
        self.assert_clean("profiles.json")
        self.assertEqual(json.loads((self.out / "profiles.json").read_bytes()), {"cases": []})

    def test_profile_subprocess_uses_private_temp(self):
        self.parent.mkdir()
        with patch.dict(os.environ, XLANG_SDK_ROOT="foreign", XLANG_PACKAGE_PATH="foreign"), \
                patch.object(profiles.subprocess, "run", return_value=subprocess.CompletedProcess(
                    [], 0, stdout=b"ok", stderr=b"")) as command:
            self.assertEqual(profiles.run(["dummy"], self.parent), "ok")
        env = command.call_args.kwargs["env"]
        self.assertFalse({"XLANG_SDK_ROOT", "XLANG_PACKAGE_PATH"} & env.keys())
        self.assertEqual({env[k] for k in ("TMP", "TEMP", "TMPDIR")}, {str(self.parent)})

    def install_http(self):
        package = self.xl.parent / "extlibs" / "xhttp"
        package.mkdir(parents=True)
        self.provider = package / "http.dll"
        self.archive = package / "http.a"
        self.provider.write_bytes(b"shared")
        self.archive.write_bytes(b"static")
        static = {"links": [self.archive.name], "native": {"sha256": http.sha256(self.archive)}}
        dynamic = {"loadlibs": [self.provider.name], "artifact": {"cSources": ["adapter.c"]},
                   "native": {"sha256": http.sha256(self.provider), "variants": {"static": "static.json"}}}
        (package / "xlang.package.json").write_text(json.dumps(dynamic), encoding="utf8")
        (package / "static.json").write_text(json.dumps(static), encoding="utf8")
        self.seen = set()

    def command(self, args, cwd, env, expected=None, *, timeout):
        self.assertEqual(cwd.parent, self.parent)
        self.assertEqual({env[k] for k in ("TEMP", "TMP", "TMPDIR")}, {str(cwd)})
        self.assertFalse({"XLANG_SDK_ROOT", "XLANG_PACKAGE_PATH"} & env.keys())
        if args[0] == self.xl:
            self.assertFalse(any(previous.exists() for previous in self.seen))
            self.seen.add(cwd)
            (cwd / "scratch").write_bytes(b"temporary")
            if args[1] == "build":
                dynamic = args[args.index("--native-linkage") + 1] == "dynamic"
                dependency = self.provider if dynamic else self.archive
                files = [{"path": str(dependency), "sha256": http.sha256(dependency)}]
                args[-1].write_bytes(b"image")
                (cwd / "inputs.json").write_text(json.dumps({"complete": True, "files": files}), encoding="utf8")
                (cwd / "import").write_text(self.provider.name if dynamic else "", encoding="utf8")
        else:
            self.assertEqual((cwd / self.provider.name).exists(), bool((cwd / "import").read_bytes()))
        return expected or "version"

    def test_http_each_mode_reclaims_inputs_images_and_copies(self):
        self.install_http()
        def imports(binary, cwd, env, command):
            return (cwd / "import").read_text(encoding="utf8").splitlines()

        with patch.dict(os.environ, XLANG_SDK_ROOT="foreign", XLANG_PACKAGE_PATH="foreign"), \
                patch.object(http, "run", side_effect=self.command), patch.object(http, "binary_imports", imports):
            http.check(self.xl, self.out, 10, ["query-reader-at"])
        self.assertEqual(len(self.seen), 6)
        self.assert_clean("report.json")
        case = json.loads((self.out / "report.json").read_bytes())["cases"]["query-reader-at"]
        self.assertEqual(set(case["standalone"]), {"auto", "static", "dynamic"})
        self.assertEqual(case["standalone"]["dynamic"]["imports"], [self.provider.name])
        self.assertEqual(self.provider.read_bytes(), b"shared")

    def test_http_timeout_after_build_cleans_everything(self):
        self.install_http()
        with patch.object(http, "run", side_effect=self.command), \
                patch.object(http, "binary_imports", side_effect=subprocess.TimeoutExpired("objdump", 1)), \
                self.assertRaises(subprocess.TimeoutExpired):
            http.check(self.xl, self.out, 10, ["query-reader-at"])
        self.assert_clean()
        self.assertEqual(self.archive.read_bytes(), b"static")


if __name__ == "__main__":
    unittest.main()
