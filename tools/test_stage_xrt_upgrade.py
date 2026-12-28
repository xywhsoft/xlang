"""Offline tests for composing a legacy SDK with the XRT replacement tree."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from stage_xrt_distribution import save
from stage_xrt_upgrade import HTTP_C, check_graph, check_http_c, install_lesson_indexes, merge_catalog, upgrade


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

    def test_case_alias_in_catalog_conflicts_even_without_installed_file(self):
        alias = dict(path="INTRO.xl", extension=dict(name="xmqtt"))
        with self.assertRaisesRegex(ValueError, "INTRO.xl"):
            merge_catalog(self.old, dict(schema=1, lessons=[self.row, alias]))
        duplicate = dict(self.old, lessons=self.old["lessons"] + [dict(path="Intro.xl")])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            merge_catalog(duplicate, self.updates)

    def test_new_lessons_need_reviewed_catalog_and_unoccupied_files(self):
        extra = dict(path="extlibs/mqtt/04.xl", extension=dict(name="xmqtt"), files=["data.txt"])
        updates = dict(schema=1, lessons=[self.row, extra])
        with TemporaryDirectory() as temp, patch("stage_xrt_upgrade.ROOT", Path(temp)):
            root = Path(temp)
            source, installed = root / "kit", root / "installed"
            authored = root / "examples/learn"
            for folder in (source, installed, authored):
                (folder / "extlibs/mqtt").mkdir(parents=True)
            save(authored / "catalog.json", updates)
            (authored / extra["path"]).write_bytes(b"import xmqtt\r\n")
            (source / extra["path"]).write_bytes(b"import xmqtt\n")
            for folder in (source, authored):
                (folder / "extlibs/mqtt/data.txt").write_bytes(b"abc")

            def merge(rows=updates):
                return merge_catalog(self.old, rows, source=source, installed=installed)

            self.assertEqual(merge()["lessons"], [self.general, self.row, self.volc, extra])
            with self.assertRaises(ValueError):
                merge_catalog(self.old, updates)
            for row in (dict(extra, title="edited"), dict(extra, path="extra.xl"),
                        dict(extra, path="intro.xl"), dict(extra, path="REDIS/A.XL")):
                with self.subTest(row=row), self.assertRaises(ValueError):
                    merge(dict(schema=1, lessons=[self.row, row]))
            for name in (extra["path"], "extlibs/mqtt/data.txt"):
                with self.subTest(name=name):
                    item = source / name
                    original = item.read_bytes()
                    item.write_bytes(b"other")
                    with self.assertRaisesRegex(ValueError, "content differs"):
                        merge()
                    item.write_bytes(original)
                    local = installed / name
                    local.write_bytes(b"keep this")
                    with self.assertRaisesRegex(ValueError, "overwrite"):
                        merge()
                    self.assertEqual(local.read_bytes(), b"keep this")
                    local.unlink()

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

    def stage_chapter(self, lesson="first.xl"):
        folder = self.kit / "extlibs/xacme"
        folder.mkdir(parents=True, exist_ok=True)
        (self.kit / "README.md").write_text("[xacme](extlibs/xacme/README.md)\n", encoding="utf8")
        (folder / "README.md").write_text(
            f"# xacme\n\n[All](../../README.md)\n\n- [Demo]({lesson})\n", encoding="utf8")
        install_lesson_indexes(self.kit, self.legacy)

    def test_shared_chapter_keeps_authored_guide_and_refreshes_lesson_links(self):
        folder = self.legacy / "extlibs/xacme"
        folder.mkdir(parents=True)
        original = "# PKCS 与 TOTP\r\n\r\n[Other](other.xl)\r\n".encode("utf-8-sig")
        (folder / "README.md").write_bytes(original)
        self.stage_chapter()
        self.stage_chapter("second.xl")
        self.assertEqual((folder / "README.md").read_bytes(), original)
        self.assertIn("(extlibs/xacme/XRT.md)", (self.legacy / "XRT.md").read_text(encoding="utf8"))
        guide = (folder / "XRT.md").read_text(encoding="utf8")
        self.assertIn("(../../XRT.md)", guide)
        self.assertIn("(second.xl)", guide)
        self.assertNotIn("first.xl", guide)

    def test_new_chapter_keeps_readme_name_on_repeated_upgrade(self):
        self.stage_chapter()
        self.stage_chapter("second.xl")
        folder = self.legacy / "extlibs/xacme"
        self.assertFalse((folder / "XRT.md").exists())
        self.assertIn("(extlibs/xacme/README.md)", (self.legacy / "XRT.md").read_text(encoding="utf8"))
        self.assertIn("(second.xl)", (folder / "README.md").read_text(encoding="utf8"))

    def test_conflicting_chapter_sidecar_is_not_overwritten(self):
        folder = self.legacy / "extlibs/xacme"
        folder.mkdir(parents=True)
        for file in ("README.md", "XRT.md"):
            (folder / file).write_bytes(b"Handwritten")
        with self.assertRaisesRegex(ValueError, "existing chapter index"):
            self.stage_chapter()
        self.assertEqual((folder / "XRT.md").read_bytes(), b"Handwritten")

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
