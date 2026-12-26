"""Scope the learning checker without hiding problems in the requested chapters."""

import json
import os
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_learning_examples as lessons


class ChapterTests(unittest.TestCase):
    def setUp(self):
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name).resolve()
        source = patch.object(lessons, "SOURCE", self.root)
        source.start()
        self.addCleanup(source.stop)
        self.mail = "extlibs/xmail/message.xl"
        self.http = "extlibs/xhttp/body.xl"
        self.other = "extlibs/xhttp-body/chunk.xl"
        self.rows = [
            dict(path=key, title=key, stdout="ok\n", extension={"name": "demo", "version": "1"})
            for key in (self.mail, self.http, self.other)
        ]
        self.rows[0]["files"] = ["helper.xl"]
        for key in (self.mail, self.http, self.other, "extlibs/xmail/helper.xl"):
            path = self.root / key
            path.parent.mkdir(exist_ok=True, parents=True)
            path.touch()
        self.index = self.root / "extlibs/index/README.md"
        self.index.parent.mkdir()
        self.index.write_text("".join(f"[lesson](../{row['path'][8:]})\n" for row in self.rows), encoding="utf8")
        self.save()

    def save(self):
        (self.root / "catalog.json").write_text(json.dumps(dict(schema=1, lessons=self.rows)), encoding="utf8")

    def test_full_catalog_and_shared_index(self):
        self.assertEqual(lessons.load_catalog(), self.rows)
        picked = lessons.load_catalog(["extlibs/xhttp", "extlibs/xmail", "extlibs/xmail"])
        self.assertEqual(picked, self.rows[:2])

    def test_exact_chapter_scope_keeps_default_strict(self):
        (self.root / self.other).unlink()
        self.assertEqual(lessons.load_catalog(["extlibs/xhttp"]), [self.rows[1]])
        with self.assertRaisesRegex(ValueError, "Catalog/source mismatch"):
            lessons.load_catalog()
        with self.assertRaisesRegex(ValueError, "Catalog/source mismatch"):
            lessons.load_catalog(["extlibs/xhttp-body"])

    def test_reject_unknown_chapter(self):
        for value in ("extlibs", "xmail", "extlibs/xmai", "../extlibs/xmail", self.mail):
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, "Unknown chapter"):
                lessons.load_catalog(["extlibs/xhttp", value])

    def test_install_always_checks_the_full_catalog_first(self):
        (self.root / self.other).unlink()
        (self.root / ("xl.exe" if os.name == "nt" else "xl")).touch()
        argv = ["check_learning_examples.py", "--runtime", str(self.root), "--chapter", "extlibs/xmail", "--install"]
        with patch.object(sys, "argv", argv), patch.object(lessons, "install_lessons") as install:
            with self.assertRaisesRegex(ValueError, "Catalog/source mismatch"):
                lessons.main()
            install.assert_not_called()

    def test_reject_missing_companion(self):
        (self.root / "extlibs/xmail/helper.xl").unlink()
        with self.assertRaisesRegex(ValueError, "Catalog/source mismatch"):
            lessons.load_catalog(["extlibs/xmail"])

    def test_reject_unlisted_file(self):
        (self.root / "extlibs/xmail/spare.xl").touch()
        with self.assertRaisesRegex(ValueError, "Catalog/source mismatch"):
            lessons.load_catalog(["extlibs/xmail"])

    def test_reject_missing_and_broken_links(self):
        for links in ("", "[ok](../xmail/message.xl)\n[bad](../xmail/missing.xl)"):
            self.index.write_text(links, encoding="utf8")
            with self.subTest(links=links), self.assertRaisesRegex(ValueError, "Learning index mismatch"):
                lessons.load_catalog(["extlibs/xmail"])

    def test_platform_stderr_requires_explicit_default_and_valid_platform(self):
        self.rows[0]["alternateStderr"] = {"win_x64": "known warning\n"}
        self.save()
        with self.assertRaisesRegex(ValueError, "stderr alternative"):
            lessons.load_catalog(["extlibs/xmail"])
        self.rows[0]["stderr"] = ""
        self.save()
        lessons.load_catalog(["extlibs/xmail"])
        for bad in ({"typo": "known warning\n"}, {"win_x64": "missing newline"}, ["anything"]):
            self.rows[0]["alternateStderr"] = bad
            self.save()
            with self.assertRaisesRegex(ValueError, "stderr alternative"):
                lessons.load_catalog(["extlibs/xmail"])

    def test_stderr_alternative_matches_the_entire_stream(self):
        with patch.object(lessons.subprocess, "run") as run:
            run.return_value.returncode = 0
            run.return_value.stdout = "ok\n"
            accepted = ("", "known warning\n")
            for value in accepted:
                run.return_value.stderr = value
                self.assertEqual(lessons.run_command(["xl"], self.root, {}, expected_stderr=accepted), "ok\n")
            for value, expected in (("known warning\nextra\n", accepted), ("known warning\n", "")):
                run.return_value.stderr = value
                with self.assertRaisesRegex(ValueError, "expected stderr"):
                    lessons.run_command(["xl"], self.root, {}, expected_stderr=expected)

    def test_reject_duplicate_and_missing_output(self):
        self.rows.append(self.rows[0])
        self.save()
        with self.assertRaisesRegex(ValueError, "duplicate"):
            lessons.load_catalog(["extlibs/xmail"])
        self.rows.pop()
        self.rows[0]["stdout"] = "no newline"
        self.save()
        with self.assertRaisesRegex(ValueError, "Expected output"):
            lessons.load_catalog(["extlibs/xmail"])


if __name__ == "__main__":
    unittest.main()
