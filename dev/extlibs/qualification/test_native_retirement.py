"""验证 M2 检查按用例清理，保留调用方文件和真实失败状态。"""

import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

if __package__:
    from . import check_native_retirement as guard
else:
    import check_native_retirement as guard


class RetirementCleanup(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name).resolve()
        self.report = self.root / "reports" / "result.json"
        self.previous = self.report.with_name("result-artifacts") / "keep.txt"
        self.previous.parent.mkdir(parents=True)
        self.previous.write_text("keep", encoding="utf-8")
        self.work = []

    def exercise(self, root, work, xl, env, name, role, source):
        self.assertTrue(all(not p.exists() for p in self.work))
        self.assertEqual(work.parent, self.report.parent)
        self.assertTrue(work.is_dir())
        for variable in ("TMPDIR", "TEMP", "TMP"):
            self.assertEqual(Path(env[variable]), work)
        self.work.append(work)
        (work / "compiler").mkdir()
        (work / "compiler" / "test.o").write_bytes(b"object")
        (work / "program.exe").touch()
        return dict(case=name, role=role, status="clean-exit", stdout_matches=True)

    def verify(self, exercise):
        argv = ["guard", "--output", str(self.report), "--root", str(self.root),
                "--case", "global_native_class_aot_fini", "--case", "lru_global_native_scope"]
        with mock.patch.object(sys, "argv", argv), \
             mock.patch.object(guard, "frozen_inputs", return_value={}), \
             mock.patch.object(guard, "exercise", side_effect=exercise):
            return guard.main()

    def assert_clean(self):
        self.assertTrue(self.work)
        self.assertTrue(all(not p.exists() for p in self.work))
        self.assertEqual(self.previous.read_text(encoding="utf-8"), "keep")

    def test_remove_each_build_before_the_next_case_and_rerun(self):
        for _ in range(2):
            self.assertEqual(self.verify(self.exercise), 0)
            self.assert_clean()
            report = json.loads(self.report.read_bytes())
            self.assertEqual(report["counts"], {"clean-exit": 2})
        self.assertEqual(len(self.work), 4)

    def test_failed_build_stays_failed(self):
        def fail(*args):
            return dict(self.exercise(*args), status="build-failure", stdout_matches=False)

        self.assertEqual(self.verify(fail), 1)
        self.assert_clean()
        self.assertEqual(json.loads(self.report.read_bytes())["counts"], {"build-failure": 2})

    def test_interrupted_build(self):
        def interrupt(*args):
            self.exercise(*args)
            raise KeyboardInterrupt

        with self.assertRaises(KeyboardInterrupt):
            self.verify(interrupt)
        self.assert_clean()

    def test_report_write_error(self):
        self.report.mkdir()
        with self.assertRaises(OSError):
            self.verify(self.exercise)
        self.assert_clean()
        self.assertTrue(self.report.is_dir())


if __name__ == "__main__":
    unittest.main()
