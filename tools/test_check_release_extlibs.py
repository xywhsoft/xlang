"""Exercise the Windows release package and example scanner with a temporary SDK."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest


TOOLS = Path(__file__).resolve().parent
SHELL = shutil.which("pwsh")


@unittest.skipUnless(os.name == "nt" and SHELL, "requires Windows and PowerShell 7")
class ReleaseScannerTests(unittest.TestCase):
    def write(self, path, text):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf8")

    def package(self, name, kind="xlang-extlib"):
        folder = self.packages / name
        spec = {
            "format": "xlang-package-1", "kind": kind, "name": name,
            "version": "1.0.0", "abiVersion": "1",
            "artifact": {"kind": "source", "xlSources": ["src/main.xl"]},
            "dependencies": [],
        }
        self.write(folder / "xlang.package.json", json.dumps(spec))
        self.write(folder / "src/main.xl", "// fixture\n")
        return folder

    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name).resolve()
        self.packages = self.root / "release/win_x64/extlibs"
        self.samples = self.root / "release/win_x64/examples/extlibs"
        self.write(self.samples / "run_extlibs.bat", "tools\\run_extlib_examples.ps1\n")
        self.write(self.root / "tools/run_extlib_examples.ps1", (TOOLS / "run_extlib_examples.ps1").read_text(encoding="utf8"))
        self.write(self.root / "src/compile/xl6_imports.c", "")
        # Only the external catalog process is stubbed. Its actual snapshot is checked separately.
        self.write(self.root / "ide/tools/refresh_extensions.py", "import sys\nassert '--check' in sys.argv\n")
        self.write(self.packages / "_common/shared.h", "// shared definitions\n")
        self.package("_native", "xlang-private-extlib")
        self.package("_older", "demo6-private-extlib")
        self.package("classic", "demo6-extlib")
        self.package("demo-client")
        self.write(self.samples / "data/main.xl", "import classic\n")
        self.write(self.samples / "net/main.xl", 'import "demo-client" as client\n')
        for number in range(27):
            folder = self.package(f"demo-{number}")
            self.write(folder / "examples/intro.xl", f'from "demo-{number}" import sample\nfrom "./util.xl" import helper\n')
            self.write(folder / "examples/util.xl", 'import "local.xl"\n')
            self.write(folder / "test/path.xl", 'string input = "C:\\\\lesson"\n')

    def scan(self, expected):
        result = subprocess.run([SHELL, "-NoProfile", "-NonInteractive", "-File",
                                 TOOLS / "check_release_extlibs.ps1", "-Root", self.root,
                                 "-PythonPath", sys.executable], capture_output=True, timeout=90)
        output = (result.stdout + result.stderr).decode("utf8", "replace")
        self.assertEqual(result.returncode, expected, output)
        self.assertIn("IDE extension catalog:", output)
        return output

    def test_both_kinds_quoted_imports_and_nested_paths(self):
        output = self.scan(0)
        self.assertIn("Release extlibs ok: 31 packages, 2 examples.", output)
        self.assertIn("Package example files checked: 54", output)

    def test_unknown_import_and_disabled_coverage(self):
        self.write(self.samples / "net/main.xl", 'import "missing-client" as client\n')
        self.write(self.packages / "demo-1/test/hidden.xl", 'if false then\n    import "demo-client" as c\nend\n')
        output = self.scan(1)
        self.assertIn("imports missing package: missing-client", output)
        self.assertIn("no example importing it: demo-client", output)
        self.assertNotIn("imports missing package: local.xl", output)

    def test_legacy_validation_still_applies(self):
        self.package("classic", "invalid-kind")
        self.package("demo-0", "xlang-private-extlib")
        self.package("_native", "xlang-extlib")
        self.write(self.packages / "_common/stray.xl", "import classic\n")
        self.write(self.packages / "demo-1/examples/path.xl", 'string input = "C:\\\\lesson"\n')
        output = self.scan(1)
        self.assertIn("manifest kind mismatch: classic", output)
        self.assertIn("must start with underscore: demo-0", output)
        self.assertIn("must use private manifest kind: _native", output)
        self.assertIn("manifest missing: release/win_x64/extlibs/_common/", output)
        self.assertIn("contains absolute drive path:", output)

    def test_runner_and_distinct_paths(self):
        self.write(self.root / "tools/run_extlib_examples.ps1", "# Wires: release/win_x64/examples/extlibs/*.xl\n")
        self.write(self.samples / "run_extlibs.bat",
                   "tools\\run_extlib_examples.ps1\nrelease\\win_x64\\examples\\extlibs\\data\\main.xl\n")
        output = self.scan(1)
        self.assertIn("not executed by run_extlibs.bat: net/main.xl", output)
        self.assertNotIn("not executed by run_extlibs.bat: data/main.xl", output)


if __name__ == "__main__":
    unittest.main()
