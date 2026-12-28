"""Source integrity, SDK matching and offline XRT lesson presentation."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from xrt_learning_guide import lessons, render


class StudyGuideTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.folder = self.root / "examples/learn"
        self.chapter = self.folder / "extlibs/mail"
        self.chapter.mkdir(parents=True)
        self.package = dict(name="xmail", version="1.0.0", abiVersion="1")
        manifest = self.root / "extlibs/xmail/xlang.package.json"
        manifest.parent.mkdir(parents=True)
        manifest.write_text(json.dumps(self.package), encoding="utf8")
        self.row = dict(path="extlibs/mail/hello.xl", extension=self.package, files=["fixture.xl"],
                        title="本机测试", stdout="</script>\n")
        (self.chapter / "hello.xl").write_bytes(b'\xef\xbb\xbfprintln("</script>")\r\n')
        (self.chapter / "fixture.xl").write_bytes(b"// test\n")

    def records(self, *rows, platform="win_x64"):
        content = dict(schema=1, lessons=rows)
        (self.folder / "catalog.json").write_text(json.dumps(content), encoding="utf8")
        return lessons(self.root, platform)

    def test_payload_is_script_safe_and_keeps_the_full_source(self):
        records = self.records(self.row)
        body = render(records).split('<script id="courses" type="application/json">')[1].split("</script>")[0]
        self.assertEqual(json.loads(body), records)
        row, = records["lessons"]
        self.assertEqual(row["command"], ".\\xl.exe run examples/learn/extlibs/mail/hello.xl")
        self.assertEqual(row["files"], {"hello.xl": 'println("</script>")\n', "fixture.xl": "// test\n"})

    def test_platform_filters_and_linux_command(self):
        only_windows = dict(self.row, platforms=["win_x64"])
        with self.assertRaisesRegex(ValueError, "no lessons"):
            self.records(only_windows, platform="linux_x64")
        linux = self.records(only_windows, self.row, platform="linux_x64")
        self.assertEqual(linux["lessons"][0]["command"], "./xl run examples/learn/extlibs/mail/hello.xl")

    def test_missing_or_inconsistent_sources(self):
        for change in (dict(extension=dict(self.package, version="2")),
                       dict(extension=dict(self.package, abiVersion="0")),
                       dict(path="extlibs/mail/hello again.xl"),
                       dict(files=["fixture.xl", "fixture.xl"]),
                       dict(files=["../other.xl"]), dict(files=["absent.xl"])):
            with self.subTest(change=change), self.assertRaises(ValueError):
                self.records(dict(self.row, **change))
        with self.assertRaisesRegex(ValueError, "duplicate"):
            self.records(self.row, dict(self.row, path="extlibs/mail/HELLO.xl"))


if __name__ == "__main__":
    unittest.main()
