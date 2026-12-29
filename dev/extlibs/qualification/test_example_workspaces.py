"""Exercise the workspace lifetime of the native and public example verifiers."""

import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

if __package__:
    from . import check_argon2_plist_native_xrt as native
    from . import check_linux_public_examples as examples
    from . import epub_lines as epub
else:
    import check_argon2_plist_native_xrt as native
    import check_linux_public_examples as examples
    import epub_lines as epub


class ExampleWorkspaces(unittest.TestCase):
    def setUp(self):
        area = tempfile.TemporaryDirectory()
        self.addCleanup(area.cleanup)
        self.root = Path(area.name).resolve()
        self.scratch = self.root / "validation"
        self.scratch.mkdir()
        self.marker = self.scratch / "keep"
        self.marker.write_text("existing", encoding="utf8")

    def assert_clean(self):
        self.assertEqual(list(self.scratch.iterdir()), [self.marker])
        self.assertEqual(self.marker.read_text(encoding="utf8"), "existing")

    def test_native_compile_failure(self):
        header = self.root / "xrt.h"
        header.touch()
        argv = ["native", "--stage", str(self.root), "--xrt", str(header),
                "--work-root", str(self.scratch)]

        def fail(command, *, env, **kwargs):
            work = Path(env["TMPDIR"])
            self.assertEqual(work.parent, self.scratch)
            self.assertEqual(env["TEMP"], env["TMPDIR"])
            (work / "partial.o").touch()
            raise subprocess.CalledProcessError(17, command)

        with patch.object(sys, "argv", argv), patch.object(subprocess, "run", fail):
            with self.assertRaises(subprocess.CalledProcessError) as error:
                native.main()
        self.assertEqual(error.exception.returncode, 17)
        self.assert_clean()

    def test_epub_interruption_and_missing_parents(self):
        argv = ["epub", "xl", str(self.scratch / "build/out/book")]
        with patch.object(sys, "argv", argv), patch.object(subprocess, "run", side_effect=KeyboardInterrupt):
            with self.assertRaises(KeyboardInterrupt):
                epub.main()
        self.assert_clean()

    def test_epub_rejects_existing_path(self):
        with patch.object(sys, "argv", ["epub", "xl", str(self.scratch)]):
            with self.assertRaises(FileExistsError):
                epub.main()
        self.assert_clean()

    def exercise_examples(self, failure):
        release = self.root / "release"
        package = release / "extlibs/plist/examples"
        package.mkdir(parents=True)
        for item in examples.EXAMPLES["plist"]:
            (package / item).touch()
        for item in ["xl", "libxl.so", "libxlc.so"]:
            (release / item).touch()
        report = self.root / "report.json"
        args = ["examples", "--release", str(release), "--output", str(report), "--timeout", "123",
                "--work-root", str(self.scratch), "--package", "plist"]
        seen = []

        def run(command, root, env, seconds):
            work = Path(env["TMPDIR"])
            self.assertEqual(seconds, 123)
            self.assertEqual(work.parent, self.scratch)
            self.assertNotIn("XLANG_PACKAGE_PATH", env)
            if work not in seen:
                self.assertTrue(all(not p.exists() for p in seen))
                seen.append(work)
            build = command[1:2] == ["build"]
            if build:
                self.assertEqual(command[-1].parent, work)
                command[-1].touch()
            return dict(exit=1 if failure and build else 0, stdout="output", stderr="")

        with patch.object(sys, "argv", args), patch.object(examples, "run", run):
            self.assertEqual(examples.main(), int(failure))
        self.assert_clean()
        self.assertEqual(len(seen), 2)
        result = json.loads(report.read_bytes())
        self.assertIsNone(result["artifacts"])
        self.assertTrue(result["runtimeUnchanged"])
        self.assertEqual(result["packages"]["plist"]["passed"], not failure)
        for case in result["packages"]["plist"]["cases"]:
            self.assertEqual(case["aot"] is None, failure)

    def test_bilingual_success(self):
        self.exercise_examples(False)

    def test_bilingual_failure(self):
        self.exercise_examples(True)


if __name__ == "__main__":
    unittest.main()
