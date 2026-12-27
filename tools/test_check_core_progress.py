"""Regression tests for evidence selection, stale source detection and rebuild checks."""
import json
from pathlib import Path
import shutil
import tempfile
import unittest
import zipfile

from check_core_progress import verify
from check_ml_extlibs import sha, tree


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.pkg = self.root / "lib/bindings/pkg.math"
        self.report = self.root / "dev/release-materials/provenance/group.json"
        self.doc = self.root / "docs/extlib-core-progress.md"
        case = self.root / "test/cases/extlib_pkg_math.xl"
        script = self.pkg / "test/works.xl"
        for path in (self.doc, self.report, case, script):
            path.parent.mkdir(parents=True, exist_ok=True)
        self.doc.write_text(
            "## 范围\n| 数值 | `pkg.math`、`other` |\n## 进度与验收\n"
            "已有 1 个 Windows x64 候选，其中 1 个为纯源码包，0 个携带上游原生库。另 1 个待复核。\n"
            "[历史](../dev/release-materials/provenance/old.json)\n"
            "[联合](../dev/release-materials/provenance/group.json)\n", encoding="utf8")
        script.write_text("assert true\n", encoding="utf8")
        case.write_text("import pkg.math\n", encoding="utf8")
        archive = self.root / "one.zip"
        self.repeat = self.root / "two.zip"
        with zipfile.ZipFile(archive, "x") as z:
            z.write(script, "extlibs/pkg.math/test/works.xl")
            z.writestr("extlibs/pkg.math/xlang.package.json", '{"name":"pkg.math"}')
        shutil.copyfile(archive, self.repeat)
        self.data = {"platform": "win_x64", "installed": False, "checks": ["check", "JIT", "AOT"],
                     "tests": [{"source": p.name, "sha256": sha(p)} for p in (script, case)],
                     "packages": {"pkg.math": {"sources": tree(self.pkg), "archive": str(archive),
                                              "rebuild": str(self.repeat), "archiveSha256": sha(archive)}}}
        self.report.write_text(json.dumps(self.data), encoding="utf8")
        old = {"name": "pkg.math", "platform": "win_x64", "sources": {"test/works.xl": "stale"}}
        self.report.with_name("old.json").write_text(json.dumps(old), encoding="utf8")

    def test_group_supersedes_history(self):
        self.assertEqual(verify(self.root, archives=True), ((1, 1, 0, 1), 2, ["other"]))

    def test_changed_source_is_rejected(self):
        (self.pkg / "test/works.xl").write_text("assert false\n", encoding="utf8")
        with self.assertRaisesRegex(ValueError, "current sources"):
            verify(self.root)

    def test_missing_test_is_rejected(self):
        self.data["tests"].pop(0)
        self.report.write_text(json.dumps(self.data), encoding="utf8")
        with self.assertRaisesRegex(ValueError, "unverified works"):
            verify(self.root)

    def test_count_and_mode_are_checked(self):
        text = self.doc.read_text(encoding="utf8")
        self.doc.write_text(text.replace("另 1 个待", "另 2 个待"), encoding="utf8")
        with self.assertRaisesRegex(ValueError, "Progress mismatch"):
            verify(self.root)
        self.doc.write_text(text, encoding="utf8")
        self.data["checks"].remove("AOT")
        self.report.write_text(json.dumps(self.data), encoding="utf8")
        with self.assertRaisesRegex(ValueError, "execution mode"):
            verify(self.root)

    def test_local_archive_check_is_explicit(self):
        self.repeat.write_bytes(b"modified")
        verify(self.root)
        with self.assertRaisesRegex(ValueError, "bad archive hash"):
            verify(self.root, archives=True)


if __name__ == "__main__":
    unittest.main()
