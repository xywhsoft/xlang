"""回归压缩库验证脚本的工作目录所有权、失败退出和报告冲突。"""

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[3]
POWERSHELL = shutil.which("pwsh") or shutil.which("powershell")
BASH = shutil.which("bash")
if os.name == "nt" and shutil.which("git"):
    git_bash = Path(shutil.which("git")).parents[1] / "bin/bash.exe"
    BASH = str(git_bash) if git_bash.is_file() else None


class CodecWorkspaces(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix="codec test ")
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name)
        self.target = self.root / "run"
        (self.root / "input").write_text("before", encoding="ascii")
        (self.root / "keep").write_bytes(b"original")

    def run_script(self, command, mode):
        env = dict(os.environ, TEMP=str(self.root), TMP=str(self.root),
                   TMPDIR=str(self.root), TEST_MODE=mode)
        return subprocess.run(command, cwd=self.root, env=env, capture_output=True, timeout=120)

    def assert_clean(self, report):
        self.assertEqual({p.name for p in self.root.iterdir()}, {"input", "keep", self.script, report})
        self.assertEqual((self.root / "keep").read_bytes(), b"original")

    @unittest.skipUnless(POWERSHELL, "PowerShell unavailable")
    def test_powershell(self):
        self.script = "gate.ps1"
        shutil.copyfile(ROOT / "tools/extlib_codec_workspace.ps1", self.root / self.script)
        script = r"""
$ErrorActionPreference = 'Stop'
. ./gate.ps1
$owned = New-CodecWorkspace -Root $PWD -Package 'codec' -WorkDirectory 'run'
try {
    [IO.File]::WriteAllText((Join-Path $owned.FullName 'test.exe'), 'test')
    if ($env:TEST_MODE -eq 'error') { throw 'injected failure' }
} finally {
    try { Write-CodecReport -Work $owned.FullName -Report @{mode=$env:TEST_MODE} }
    finally { Remove-CodecWorkspace $owned }
}
"""
        cmd = [POWERSHELL, "-NoProfile", "-Command", script]
        report = self.root / "run.json"
        for mode in ("success", "error"):
            result = self.run_script(cmd, mode)
            self.assertEqual(result.returncode, int(mode == "error"), result.stderr)
            self.assert_clean(report.name)
            self.assertEqual(json.loads(report.read_bytes()), {"mode": mode})
            previous = report.read_bytes()
            self.assertNotEqual(self.run_script(cmd, "collision").returncode, 0)
            self.assertEqual(report.read_bytes(), previous)
            self.assert_clean(report.name)
            report.unlink()
        self.target.mkdir()
        sentinel = self.target / "source.bin"
        sentinel.write_bytes(b"unchanged")
        self.assertNotEqual(self.run_script(cmd, "occupied").returncode, 0)
        self.assertEqual(sentinel.read_bytes(), b"unchanged")
        self.assertFalse(report.exists())

    @unittest.skipUnless(BASH, "Bash unavailable")
    def test_bash(self):
        self.script = "gate.sh"
        shutil.copyfile(ROOT / "tools/extlib_codec_workspace.sh", self.root / self.script)
        script = r"""
set -euo pipefail
export PATH=/usr/bin:/bin:$PATH
root=$PWD
source ./gate.sh
input_paths() { printf '%s\0' input; }
codec_gate_begin codec run 'codec PASS'
printf test > "$work/test.exe"
case "$TEST_MODE" in
    error) exit 43 ;;
    interrupted) kill -TERM "$$" ;;
    early) exit 0 ;;
    drift) printf changed > input ;;
esac
completed=1
"""
        cmd = [BASH, "--noprofile", "--norc", "-c", script]
        report = self.root / "run.report.txt"
        for mode, code in (("success", 0), ("error", 43), ("interrupted", 143), ("early", 125), ("drift", 125)):
            result = self.run_script(cmd, mode)
            self.assertEqual(result.returncode, code, result.stderr)
            self.assertEqual(b"codec PASS" in result.stdout, code == 0)
            self.assert_clean(report.name)
            self.assertIn(f"exit={code}\n", report.read_text(encoding="utf8"))
            report.unlink()
        report.write_bytes(b"original")
        self.assertEqual(self.run_script(cmd, "collision").returncode, 2)
        self.assertEqual(report.read_bytes(), b"original")
        self.assert_clean(report.name)
        report.unlink()
        self.target.mkdir()
        sentinel = self.target / "source.bin"
        sentinel.write_bytes(b"unchanged")
        self.assertNotEqual(self.run_script(cmd, "occupied").returncode, 0)
        self.assertEqual(sentinel.read_bytes(), b"unchanged")
        self.assertFalse(report.exists())


if __name__ == "__main__":
    unittest.main()
