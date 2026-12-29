"""Regression tests for evidence selection, stale source detection and rebuild checks."""
import json
from pathlib import Path
import shutil
import tempfile
import unittest
import zipfile

from check_core_progress import current_report, package_tests, verify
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

    def test_embedding_candidate_tracks_retrieval_dependency(self):
        vectors = self.root / "lib/bindings/vectordb"
        vectors.mkdir()
        retrieval = vectors / "retrieval.xl"
        retrieval.write_text("assert false", encoding="utf-8")
        folder = self.root / "lib/bindings/embeddings"
        folder.mkdir()
        (folder / "words.xl").write_text("assert true", encoding="utf-8")
        sources = tree(folder)

        def receipt():
            return {"sources": sources, "reference": {"vectordbSources": tree(vectors)}}

        old = receipt()
        retrieval.write_text("assert true", encoding="utf-8")
        fresh = receipt()
        candidates = [("old.json", old, old)]
        with self.assertRaisesRegex(ValueError, "test dependencies"):
            current_report(self.root, "embeddings", {"embeddings": candidates})
        candidates.append(("fresh.json", fresh, fresh))
        for order in (candidates, list(reversed(candidates))):
            self.assertEqual(current_report(self.root, "embeddings", {"embeddings": order})[0], "fresh.json")
        with self.assertRaisesRegex(ValueError, "expected one report"):
            current_report(self.root, "embeddings", {"embeddings": candidates + [("another.json", fresh, fresh)]})
        del fresh["reference"]["vectordbSources"]
        with self.assertRaisesRegex(ValueError, "test dependencies"):
            current_report(self.root, "embeddings", {"embeddings": candidates})

    def test_empty_companion_snapshot_does_not_count_as_verification(self):
        folder = self.root / "lib/bindings/embeddings"
        folder.mkdir()
        (folder / "words.xl").write_text("assert true", encoding="utf-8")
        report = {"sources": tree(folder), "reference": {"vectordbSources": {}}}
        with self.assertRaisesRegex(ValueError, "test dependencies"):
            current_report(self.root, "embeddings", {"embeddings": [("empty.json", report, report)]})

    def test_validation_companions_follow_the_tested_archive_and_current_sources(self):
        bindings = self.root / "lib/bindings"

        def candidate(name, receipt):
            folder = bindings / name
            folder.mkdir(exist_ok=True)
            (folder / "module.xl").write_text("assert true", encoding="utf-8")
            receipt["sources"] = tree(folder)
            return name + ".json", receipt, receipt

        vectors = candidate("vectordb", {})[2]["sources"]
        for name, companion, details in (
            ("icu", "harfbuzz", {"reference": {"harfbuzzArchiveSha256": "a" * 64}}),
            ("clip", "tokenizers", {"dependency": {"name": "tokenizers", "archiveSha256": "a" * 64}}),
            ("embeddings", "tokenizers", {"reference": {"vectordbSources": vectors,
                                                       "transformer": {"tokenizersArchiveSha256": "a" * 64}}}),
        ):
            with self.subTest(name=name):
                dependency = {"archiveSha256": "b" * 64}
                index = {name: [candidate(name, details)], companion: [candidate(companion, dependency)]}
                with self.assertRaisesRegex(ValueError, "test dependencies"):
                    current_report(self.root, name, index)
                dependency["archiveSha256"] = "a" * 64
                self.assertEqual(current_report(self.root, name, index)[0], name + ".json")
                (bindings / companion / "module.xl").write_text("assert false", encoding="utf-8")
                with self.assertRaisesRegex(ValueError, "test dependencies"):
                    current_report(self.root, name, index)

    def test_layout_receipt_needs_the_companion_digest_only_for_paired_runs(self):
        folder = self.root / "lib/bindings/icu"
        folder.mkdir()
        (folder / "icu.xl").write_text("assert true", encoding="utf-8")
        item = {"sources": tree(folder), "tests": []}
        index = {"icu": [("icu.json", item, item)]}
        self.assertEqual(current_report(self.root, "icu", index)[0], "icu.json")
        item["tests"].append({"source": "layout.xl"})
        with self.assertRaisesRegex(ValueError, "test dependencies"):
            current_report(self.root, "icu", index)

    def test_group_supersedes_history(self):
        self.assertEqual(verify(self.root, archives=True), ((1, 1, 0, 1), 2, ["other"]))

    def test_retained_package_is_independent_of_scratch_paths(self):
        package = self.data["packages"]["pkg.math"]
        retained = self.root / (package["archiveSha256"] + ".zip")
        self.repeat.rename(retained)
        Path(package["archive"]).unlink()
        self.assertEqual(verify(self.root, store=self.root), ((1, 1, 0, 1), 2, ["other"]))
        with self.assertRaises(FileNotFoundError):
            verify(self.root, archives=True)
        retained.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "missing or changed package"):
            verify(self.root, store=self.root)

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

    def test_joint_report_excludes_other_packages(self):
        self.data["packages"]["vectordb"] = {"sources": {"old": "superseded"}}
        self.data["tests"][0]["source"] = "pkg.math/test/works.xl"
        self.data["tests"][1]["source"] = "test/cases/extlib_pkg_math.xl"
        self.data["tests"].append({"source": "reference.xl", "sha256": "generated"})
        self.data["tests"].append({"source": "vectordb/test/works.xl", "sha256": "other"})
        self.assertEqual(package_tests("pkg.math", self.data), self.data["tests"][:2])
        self.assertEqual(package_tests("vectordb", self.data), self.data["tests"][2:])
        self.data["tests"].append({"source": "orphan.xl", "sha256": "orphan"})
        with self.assertRaisesRegex(ValueError, "Unknown owner"):
            package_tests("pkg.math", self.data)

    def test_complete_list_and_packaged_c_sources(self):
        self.doc.write_text(self.doc.read_text("utf8").replace("、`other`", "").replace(
            "另 1 个待复核。", "清单已全部覆盖。"), encoding="utf8")
        self.assertEqual(verify(self.root), ((1, 1, 0, 0), 2, []))
        source = self.pkg / "helper.c"
        source.write_text("int helper(void) { return 1; }", encoding="utf8")
        package = self.data["packages"]["pkg.math"]
        package["sources"] = tree(self.pkg)
        with zipfile.ZipFile(package["archive"], "a") as z:
            z.writestr("extlibs/pkg.math/helper.c", "stale")
        shutil.copyfile(package["archive"], self.repeat)
        package["archiveSha256"] = sha(self.repeat)
        self.report.write_text(json.dumps(self.data), encoding="utf8")
        with self.assertRaisesRegex(ValueError, "stale packaged source helper.c"):
            verify(self.root, archives=True)

    def test_local_archive_check_is_explicit(self):
        self.repeat.write_bytes(b"modified")
        verify(self.root)
        with self.assertRaisesRegex(ValueError, "bad archive hash"):
            verify(self.root, archives=True)


if __name__ == "__main__":
    unittest.main()
