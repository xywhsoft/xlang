"""Regression tests for the source-package migration checks."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from check_xrt_migration import BYTES, TEXT, check_inputs, check_transfers, migrate_redis, sha256


def call(name):
    status = (f'int native_status = {name}(arg, &native_raw.e0, &native_raw.e1);\n'
              'if (native_status != 0) { if (!fs3.failed && !xrtGetError()) '
              f'xl6ForeignStatusFailureV1(native_status, "{name}"); xl6ErrorScopeCaptureFailure(&fs3); }}\n')
    if name in BYTES:
        return status + "v4=xl6COutputBytesTakeV1(native_raw.e0,(uint64_t)native_raw.e1,!fs3.failed && !xrtGetError());\n"
    return status + ("if(!xl6COutputTextTakeTrustedUtf8V1(native_raw.e0,(uint64_t)native_raw.e1,!fs3.failed,&v4))"
                     "xl6ErrorScopeCaptureFailure(&fs3);\n")


class Transfers(unittest.TestCase):
    def setUp(self):
        self.code = "".join(call(name) * count for name, count in {**BYTES, **TEXT}.items())

    def test_each_site(self):
        self.assertEqual(check_transfers(self.code), {**BYTES, **TEXT})
        for name in {**BYTES, **TEXT}:
            with self.subTest(name=name), self.assertRaises(ValueError):
                check_transfers(self.code.replace(call(name), "", 1))
        with self.assertRaises(ValueError):
            check_transfers(self.code + call("recordParams"))

    def test_reject_substitution_at_one_site(self):
        for before, after in (
            ("&native_raw.e1", "&other.e1"),
            ("!= 0", "== 0"),
            ('"xl6XhttpHeadersBuild"', '"other"'),
            ("OutputBytesTake", "OutputBytesCopy"),
            ("TextTakeTrustedUtf8", "TextTake"),
            ("(native_raw.e0,", "(other.e0,"),
            ("(uint64_t)native_raw.e1", "strlen(native_raw.e0)"),
            ("!fs3.failed,&v4", "true,&v4"),
            ("!fs3.failed && !xrtGetError());", "!fs4.failed && !xrtGetError());"),
            ("CaptureFailure(&fs3)", "CaptureFailure(&fs4)"),
        ):
            with self.subTest(before=before), self.assertRaises(ValueError):
                check_transfers(self.code.replace(before, after, 1))

    def test_import_only(self):
        migrated = "import xredis as redis\nredis.command()"
        self.assertEqual(migrate_redis("import redis\nredis.command()"), migrated)
        self.assertEqual(migrate_redis(migrated), migrated)
        for text in ("", "import redis as db\n", "import redis\nimport redis\n",
                     "import redis\n" + migrated, "import xredis as redis\n" + migrated):
            with self.assertRaises(ValueError):
                migrate_redis(text)


class Inputs(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.package = self.root / "sample"
        self.package.mkdir()
        self.main = self.root / "main.xl"
        spec = dict(name="sample", artifact=dict(kind="source", cSources=["native.c"], xlSources=["api.xl"]))
        (self.package / "xlang.package.json").write_text(json.dumps(spec), encoding="utf8")
        (self.package / "vendor").mkdir()
        for key in ("native.c", "api.xl", "api.h", "vendor/sample.h"):
            (self.package / key).touch()
        self.main.touch()
        self.files = [dict(path=str(p), sha256=sha256(p)) for p in self.root.rglob("*") if p.is_file()]

    def check(self, files, complete=True, path=None, override=None):
        report = dict(files=files, complete=complete, XLANG_PACKAGE_PATH=path)
        return check_inputs(report, self.package, [self.main], override, self.root / "sdk")

    def test_installed_or_override(self):
        self.assertEqual(self.check(self.files), 6)
        self.assertEqual(self.check(self.files, path=str(self.root), override=self.root), 6)
        with self.assertRaises(ValueError):
            self.check(self.files, path=str(self.root))
        with self.assertRaises(ValueError):
            self.check(self.files, complete=False)

    def test_missing_repeated_and_external_files(self):
        for name in ("api.xl", "native.c", "sample.h", "xlang.package.json", "main.xl"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                self.check([f for f in self.files if Path(f["path"]).name != name])
        with self.assertRaises(ValueError):
            self.check(self.files + self.files)
        for key in ("old.xl", "native.c", "header.h", "legacy.inc", "xlang.package.json"):
            other = self.root / key
            other.touch()
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.check([*self.files, dict(path=str(other), sha256=sha256(other))])

    def test_sdk_headers_only(self):
        sdk = self.root / "sdk"
        sdk.mkdir()
        for key in ("xrt_decl.h", "other.xl", "manifest.json", "foreign.c"):
            path = sdk / key
            path.touch()
            files = [*self.files, dict(path=str(path), sha256=sha256(path))]
            if path.suffix == ".h":
                self.assertEqual(self.check(files), 7)
                path.write_bytes(b"changed")
            with self.subTest(key=key), self.assertRaises(ValueError):
                self.check(files)

    def test_header_changed(self):
        (self.package / "api.h").write_bytes(b"changed")
        with self.assertRaises(ValueError):
            self.check(self.files)


if __name__ == "__main__":
    unittest.main()
