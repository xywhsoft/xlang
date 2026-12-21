"""Offline checks for migration of the categorized XRT examples."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

if __package__:
    from .stage_xrt_examples import COMPANIONS, IMPORTS, REWRITES, ROOT, migrate, stage
else:
    from stage_xrt_examples import COMPANIONS, IMPORTS, REWRITES, ROOT, migrate, stage


class MigrationTests(unittest.TestCase):
    def setUp(self):
        scratch = TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.runtime = Path(scratch.name) / "old"
        self.source = self.runtime / "examples/extlibs"
        self.out = self.runtime.parent / "new/examples/extlibs"
        self.source.mkdir(parents=True)
        for name, (old, _) in IMPORTS.items():
            path = self.source / Path(name).name
            path.write_bytes(f'\ufeffimport {old} // sample\r\nprintln("import {old}")\r\n'.encode("utf8"))
        for name, (relative, _) in REWRITES.items():
            path = self.source / Path(name).name
            path.write_bytes((ROOT / "lib/bindings" / relative).read_bytes())

    def test_normalize_flat_sources_and_restage_categorized(self):
        self.assertEqual(stage(self.runtime, self.out), sorted([*IMPORTS, *REWRITES]))
        for name, (old, new) in IMPORTS.items():
            expected = f'import {new} as {old} // sample\nprintln("import {old}")\n'
            self.assertEqual((self.out / name).read_bytes(), expected.encode("utf8"))
        other = self.runtime.parent / "other"
        stage(self.out.parent.parent, other)
        self.assertEqual(len(COMPANIONS), 6)
        for name in COMPANIONS:
            self.assertEqual((self.out / name).read_bytes(),
                             (ROOT / "examples/xrt_c" / name).read_text(encoding="utf8").encode())
        for path in (p for p in self.out.rglob("*") if p.is_file()):
            self.assertEqual(path.read_bytes(), (other / path.relative_to(self.out)).read_bytes())

    def test_preserve_edited_c_companions(self):
        source = self.source / "mqtt_c.c"
        source.write_bytes(b"/* local changes */")
        with self.assertRaisesRegex(ValueError, "local changes"):
            stage(self.runtime, self.out)
        self.assertFalse(self.out.exists())
        self.assertEqual(source.read_bytes(), b"/* local changes */")

    def test_nonstandard_imports_are_not_silently_changed(self):
        for text in ('// import redis\n', 'import redis as db\n', 'import redis\nimport redis\n'):
            with self.subTest(text=text), self.assertRaisesRegex(ValueError, "one import"):
                migrate("database/redis.xl", text)

    def test_no_partial_output_for_edited_example(self):
        (self.source / "xssh.xl").write_text("import xssh\n// my version\n", encoding="utf8")
        with self.assertRaisesRegex(ValueError, "local changes"):
            stage(self.runtime, self.out)
        self.assertFalse(self.out.exists())

    def test_output_must_be_new_and_outside_input(self):
        with self.assertRaisesRegex(ValueError, "outside"):
            stage(self.runtime, self.runtime / "new")
        self.out.mkdir(parents=True)
        with self.assertRaisesRegex(ValueError, "fresh"):
            stage(self.runtime, self.out)

    def test_reject_ambiguous_nested_sources(self):
        source = self.source / "redis.xl"
        for group in ("legacy", "data"):
            (self.source / group).mkdir()
            (self.source / group / source.name).write_bytes(source.read_bytes())
        source.unlink()
        with self.assertRaisesRegex(ValueError, "Ambiguous"):
            stage(self.runtime, self.out)
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()
