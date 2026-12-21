"""Offline tests for composing a legacy SDK with the XRT replacement tree."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from stage_xrt_distribution import save
from stage_xrt_upgrade import HTTP_C, check_graph, check_http_c, merge_catalog, upgrade


class CatalogTests(unittest.TestCase):
    def setUp(self):
        self.volc = dict(path="volc/a.xl", extension=dict(name="volc.core"))
        self.general = dict(path="intro.xl")
        self.old = dict(schema=1, marker=3, lessons=[
            self.general, dict(path="redis/a.xl", extension=dict(name="redis")), self.volc])
        self.row = dict(path="redis/a.xl", extension=dict(name="xredis", version="1"))
        self.updates = dict(schema=1, lessons=[self.row])

    def test_replace_one_lesson_and_keep_the_others(self):
        merged = merge_catalog(self.old, self.updates)
        self.assertEqual(merged["marker"], 3)
        self.assertEqual(merged["lessons"], [self.general, self.row, self.volc])
        self.assertEqual(self.old["lessons"][1]["extension"]["name"], "redis")

    def test_reject_duplicate_missing_extra_and_wrong_target(self):
        for rows in ([], [self.row, self.row], [self.row, self.volc],
                     [dict(self.row, extension=dict(name="other"))]):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                merge_catalog(self.old, dict(schema=1, lessons=rows))

    def test_preserve_existing_unrelated_mismatch_only(self):
        peer = dict(name="peer", version="1", abiVersion="1")
        old = {"other": dict(dependencies=[peer])}
        self.assertEqual(len(check_graph(old, old)), 1)
        self.assertRaises(ValueError, check_graph, {}, old)
        self.assertRaises(ValueError, check_graph, old, {**old, "peer": dict(peer, abiVersion="2")})
        managed = {"other": dict(dependencies=[dict(peer, name="xhttp.client")])}
        self.assertRaises(ValueError, check_graph, managed, managed)

    def test_unknown_package_consumer_cannot_be_stranded(self):
        required = dict(name="mqtt", version="1", abiVersion="1")
        old = {"app": dict(dependencies=[required]), "mqtt": required}
        self.assertRaises(ValueError, check_graph, old, {"app": old["app"]})


class MigrationTests(unittest.TestCase):
    def setUp(self):
        scratch = TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name).resolve()
        self.legacy = self.root / "old"
        self.kit = self.root / "kit"
        self.legacy.mkdir()
        self.kit.mkdir()

    def test_reject_overwriting_custom_http_c_example_or_helper(self):
        for name in HTTP_C:
            (self.kit / name).write_bytes(b"example\n")
        check_http_c(self.legacy, self.kit)
        for name in HTTP_C:
            old = self.legacy / name
            old.write_bytes(b"mine")
            self.assertRaisesRegex(ValueError, "locally modified", check_http_c, self.legacy, self.kit)
            old.write_bytes(b"example\r\n")
            check_http_c(self.legacy, self.kit)

    def test_never_write_in_place(self):
        for target in (self.legacy, self.kit, self.kit / "new", self.legacy / "output"):
            with self.subTest(target=target), self.assertRaises(ValueError):
                upgrade(self.legacy, self.kit, target)
        self.assertEqual(list(self.legacy.iterdir()), [])

    def test_reject_partial_kit_before_copy(self):
        save(self.kit / "report.json", dict(packages={}))
        out = self.root / "upgrade"
        self.assertRaisesRegex(ValueError, "complete", upgrade, self.legacy, self.kit, out)
        self.assertFalse(out.exists())


if __name__ == "__main__":
    unittest.main()
