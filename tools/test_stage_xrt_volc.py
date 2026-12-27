"""Validate Volc migration without contacting any service or using account data."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from stage_xrt_volc import (BINDING, CLIENT, CORE, DEPENDENTS, HEADER, IMPORT, LEGACY_IMPORT,
                            OLD_COMMENT, REPLACEMENT, assemble, migrate)


SOURCE = HEADER + """
void finish(void)
{
\tif ( engine ) {
\t\t(void)xrtNetEngineStop(engine);
\t\t(void)xrtNetEngineDestroy(engine);
\t}
}
"""


def manifest(path, dependencies):
    path.mkdir(parents=True)
    data = dict(name=path.name, version="1.0.0", abiVersion="1",
                artifact={"kind": "source"}, dependencies=dependencies)
    if path.name == CORE:
        data["artifact"]["xlSources"] = [BINDING]
    (path / "xlang.package.json").write_text(json.dumps(data), encoding="utf8")


class VolcMigrationTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.legacy = self.root / "legacy"
        self.packages = self.root / "next/extlibs"
        self.old = self.legacy / "extlibs"
        self.source = self.old / CORE / "x_volc_core_native.c"
        for name in DEPENDENTS:
            dep = "xhttp.client" if name == CORE else CORE
            manifest(self.old / name, [dict(name=dep, version="1.0.0", abiVersion="1")])
        self.binding = self.old / CORE / BINDING
        self.binding.parent.mkdir()
        self.binding.write_text(OLD_COMMENT + "\n// public API\n")
        self.source.write_bytes(SOURCE.replace("\n", "\r\n").encode())
        manifest(self.packages / CLIENT, [])

    def test_update_in_a_copy_and_restage(self):
        before = self.source.read_bytes()
        (self.old / CORE / "test").mkdir()
        (self.old / CORE / "test/check.sh").write_text("obsolete")
        (self.old / CORE / "NOTICE").write_text("notice")
        migrate(self.legacy, self.packages)
        new = self.packages / CORE
        data = json.loads((new / "xlang.package.json").read_bytes())
        self.assertEqual(data["dependencies"][0]["name"], CLIENT)
        updated = (new / self.source.name).read_text()
        self.assertIn(REPLACEMENT, updated)
        self.assertNotIn("xrtNetEngineStop(", updated)
        self.assertIn("xrtNetEngineTryDestroy(", updated)
        self.assertEqual(self.source.read_bytes(), before)
        self.assertFalse((new / "test").exists())
        self.assertEqual((new / "NOTICE").read_text(), "notice")
        second = self.root / "second"
        manifest(second / CLIENT, [])
        migrate(self.packages.parent, second)
        self.assertEqual((second / CORE / self.source.name).read_text(), updated)
        for path in (new, second / CORE):
            self.assertEqual((path / BINDING).read_text(), IMPORT + "\n// public API\n")
        self.assertTrue(self.binding.read_text().startswith(OLD_COMMENT))

    def test_legacy_client_import_migrates_without_editing_the_source(self):
        original = LEGACY_IMPORT + "\n// public API\n"
        self.binding.write_text(original)
        migrate(self.legacy, self.packages)
        self.assertEqual((self.packages / CORE / BINDING).read_text(), IMPORT + "\n// public API\n")
        self.assertEqual(self.binding.read_text(), original)

    def test_custom_binding_requires_review(self):
        for text in ('import "other"', OLD_COMMENT + "\n" + IMPORT, LEGACY_IMPORT + "\n" + IMPORT):
            self.binding.write_text(text)
            with self.assertRaisesRegex(ValueError, "Volc imports"):
                self.stage_custom()

    def stage_custom(self):
        with TemporaryDirectory() as temp:
            packages = Path(temp)
            manifest(packages / CLIENT, [])
            migrate(self.legacy, packages)

    def test_preserve_existing_output(self):
        with self.assertRaisesRegex(ValueError, "new output"):
            assemble(self.legacy, self.packages)
        self.assertTrue((self.packages / CLIENT / "xlang.package.json").is_file())

    def test_legacy_sdk_is_read_only(self):
        with self.assertRaisesRegex(ValueError, "outside"):
            assemble(self.legacy, self.old / "newdir/sub")
        self.assertFalse((self.old / "newdir").exists())

    def test_different_client_abi(self):
        path = self.packages / CLIENT / "xlang.package.json"
        data = json.loads(path.read_bytes())
        data["abiVersion"] = "2"
        path.write_text(json.dumps(data))
        with self.assertRaisesRegex(ValueError, "version or ABI"):
            migrate(self.legacy, self.packages)
        self.assertFalse((self.packages / CORE).exists())

    def test_custom_transport_requires_review(self):
        self.source.write_text(SOURCE.replace(HEADER, '#include "custom.h"'))
        with self.assertRaisesRegex(ValueError, "HTTP include"):
            migrate(self.legacy, self.packages)

    def test_custom_retirement_requires_review(self):
        self.source.write_text(SOURCE.replace("xrtNetEngineStop(engine)", "my_stop(engine)"))
        with self.assertRaisesRegex(ValueError, "engine cleanup"):
            migrate(self.legacy, self.packages)


if __name__ == "__main__":
    unittest.main()
