"""The offline reference must bind declarations to the same SDK as its examples."""

from base64 import b64decode
from io import BytesIO
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

from check_xrt_sample_runs import CASES
from xrt_example_browser import QUICK_START, declarations, digest, render, source_archive, starter_paths


class BrowserTests(unittest.TestCase):
    def setUp(self):
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.sdk = Path(work.name) / "win_x64"
        self.source = self.sdk / "extlibs/xmail/src/main.xl"
        self.source.parent.mkdir(parents=True)
        self.source.write_bytes(b"first\nsecond\n")
        dll = self.sdk / "xlc.dll"
        dll.write_bytes(b"compiler")
        self.path = "release/win_x64/extlibs/xmail/src/main.xl"
        self.meta = dict(runtimeSha256=digest(dll), packages=["xmail"], inputs={self.path: digest(self.source)})
        self.module = dict(category="extension", module="xmail", name="xmail", kind="module", id="mail",
                           source=self.path, sourceLine=1, signature="import xmail", requiredImport="xmail")
        self.method = dict(self.module, name="xmail.read", kind="function", sourceLine=2,
                           id="read", signature="xmail.read()")
        self.catalog = dict(extensionCatalog=self.meta, entries=[self.module, self.method])

    def check(self):
        return declarations(self.sdk, self.catalog, ["xmail"])

    def test_starters_match_the_printed_guide_and_fall_back_for_older_kits(self):
        original = {f"extlibs/{name}/examples/{stem}.xl": output
                    for name, (stem, output) in CASES.items()}
        self.assertEqual(starter_paths(original), sorted(original, key=lambda path: path.split("/")[1]))
        programs = dict(original)
        for name, stem in QUICK_START.items():
            programs[f"extlibs/{name}/examples/{stem}.xl"] = "output"
        guide = (Path(__file__).resolve().parents[1] / "docs/xrt-quick-start.md").read_text(encoding="utf8")
        paths = starter_paths(programs)
        self.assertEqual(len(paths), 25)
        self.assertEqual({p.split("/")[1] for p in paths}, set(CASES))
        for path in paths:
            self.assertEqual(guide.count(f"[`{path}`]"), 1)

    def test_starters_reject_missing_or_helper_sources(self):
        programs = {f"extlibs/{name}/examples/{stem}.xl": output
                    for name, (stem, output) in CASES.items()}
        path = next(iter(programs))
        programs[path] = None
        with self.assertRaisesRegex(ValueError, "missing runnable starter"):
            starter_paths(programs)
        del programs[path]
        with self.assertRaisesRegex(ValueError, "missing runnable starter"):
            starter_paths(programs)

    def test_matching_declarations_and_overloads(self):
        self.catalog["entries"].append(dict(self.method, id="overload", signature="xmail.read(int n)"))
        imports, rows = self.check()
        self.assertEqual(imports, {"xmail": "import xmail"})
        self.assertEqual([row[1] for row in rows], ["xmail", "xmail.read", "xmail.read"])
        self.assertEqual(rows[2][4:], ["extlibs/xmail/src/main.xl", 2])

    def test_stale_compiler_or_sources(self):
        with self.assertRaisesRegex(ValueError, "compiler"):
            declarations(self.sdk, self.catalog, ["xmail", "xwork"])
        self.source.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "input changed"):
            self.check()
        (self.sdk / "xlc.dll").write_bytes(b"new")
        with self.assertRaisesRegex(ValueError, "compiler"):
            self.check()

    def test_wrong_import_line_or_repeated_ids(self):
        for field, value in (("sourceLine", 0), ("sourceLine", 3), ("requiredImport", "xwork"), ("id", "mail")):
            self.catalog["entries"][1] = {**self.method, field: value}
            with self.subTest(field=field, value=value), self.assertRaises(ValueError):
                self.check()

    def test_reject_external_source_paths(self):
        self.meta["inputs"] = {"release/win_x64/extlibs/../src/main.xl": digest(self.source)}
        with self.assertRaisesRegex(ValueError, "invalid package path"):
            self.check()

    def test_download_preserves_paths_and_source_bytes(self):
        files = {
            "xb/examples/run.xl": b'\xef\xbb\xbffrom "../../xa/examples/part.xl" import value\r\n',
            "xa/examples/part.xl": b'from "nested/helper.xl" import value\n',
            "xa/examples/nested/helper.xl": 'println("示例")\n'.encode(),
            "xb/examples/unused.xl": b"unused",
        }
        keys = list(files)[:3]
        data = source_archive(keys, files)
        self.assertEqual(data, source_archive(keys, files))
        with ZipFile(BytesIO(b64decode(data, validate=True))) as archive:
            self.assertEqual(archive.namelist(), keys)
            for key in keys:
                self.assertEqual(archive.read(key), files[key])

    def test_download_rejects_non_example_paths(self):
        for key in ("../xa/examples/run.xl", "xa/examples/../run.xl", "/xa/examples/run.xl",
                    "xa/examples/a\\b.xl", "xa/examples/file.exe", "xa/src/run.xl"):
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, "archive path"):
                source_archive([key], {key: b""})

    def test_embedded_markup_remains_data(self):
        payload = {"example": "</script><script>throw 1</script>\n中文 & \\u003c"}
        text = render("@@DATA@@", payload)
        self.assertNotIn("<", text)
        self.assertEqual(json.loads(text), payload)
        for bad in ("", "@@DATA@@@@DATA@@"):
            with self.assertRaises(ValueError):
                render(bad, payload)


if __name__ == "__main__":
    unittest.main()
