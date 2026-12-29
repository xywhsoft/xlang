"""Check package retention and cleanup on success and subprocess failure."""
import json
import shutil
from pathlib import Path
import subprocess
import sys
from types import SimpleNamespace
import tempfile
import unittest
from unittest.mock import patch

import core_package_store as packages
from check_ml_extlibs import archive_package, sha, tree


class StoreTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.store = Path(directory.name)
        self.source = self.store / "input.zip"
        self.source.write_bytes(b"test")
        self.marker = self.store / "existing"
        self.marker.mkdir()

    def check_invocation(self, command, **kwargs):
        self.work = Path(command[command.index("--work") + 1])
        self.assertEqual(self.work.parent, self.store.resolve())
        for key in ("TMP", "TEMP", "TMPDIR"):
            self.assertEqual(Path(kwargs["env"][key]), self.work / "temp")
        self.assertEqual((self.work / "downloads/input.zip").read_bytes(), b"test")
        (self.work / "temp/artifact").write_bytes(b"scratch")

    def test_seed_copies_only_the_selected_matching_sdk(self):
        sdk = self.store / "taglib-cache" / ("a" * 24)
        sdk.mkdir(parents=True)
        (sdk / "lib.a").write_bytes(b"SDK")
        (sdk / "checksums.json").write_text(json.dumps(tree(sdk)), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "matching package"):
            packages.seed_sdk(self.store / "other", "sox", sdk)
        work = self.store / "work"
        packages.seed_sdk(work, "taglib", sdk)
        (work / sdk.parent.name / sdk.name / "lib.a").write_bytes(b"local copy")
        self.assertEqual((sdk / "lib.a").read_bytes(), b"SDK")
        (sdk / "lib.a").write_bytes(b"bad")
        with self.assertRaisesRegex(ValueError, "differ from checksums"):
            packages.seed_sdk(self.store / "changed", "taglib", sdk)

    def test_nested_inputs_are_selective_and_stay_under_root(self):
        root = self.store / "cache"
        source = root / "vectors/input.bin"
        source.parent.mkdir(parents=True)
        source.write_bytes(b"vectors")
        (root / "unused").write_bytes(b"unused")
        work = self.store / "work"
        packages.seed_inputs(work, [Path("vectors/input.bin")], root)
        self.assertEqual((work / "downloads/vectors/input.bin").read_bytes(), b"vectors")
        self.assertFalse((work / "downloads/unused").exists())
        with self.assertRaisesRegex(ValueError, "outside"):
            packages.seed_inputs(work, [Path("../input.zip")], root)
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            packages.seed_inputs(work, [source], root)

    def test_model_options_prefer_pinned_retained_tokenizers(self):
        original = self.store / "missing.zip"
        source = self.store / "tokens.zip"
        source.write_bytes(b"test dependency")
        report = self.store / "tokens.json"
        digest = sha(source)
        retained = self.store / (digest + ".zip")
        source.rename(retained)
        report.write_text(json.dumps({"archive": str(original), "archiveSha256": digest}), encoding="utf-8")
        with patch.dict(sys.modules, {"check_clip_extlib": SimpleNamespace(TOKEN_REPORT=report)}):
            self.assertEqual(packages.model_options(self.store, "embeddings", False), [])
            self.assertEqual(packages.model_options(self.store, "embeddings", True),
                             ["--transformer", "--tokenizers", retained])
            self.assertEqual(packages.model_options(self.store, "clip", False), ["--tokenizers", retained])
            with self.assertRaisesRegex(ValueError, "only for embeddings"):
                packages.model_options(self.store, "clip", True)
            original.write_bytes(retained.read_bytes())
            retained.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "tokenizers ZIP"):
                packages.model_options(self.store, "clip", False)
            retained.unlink()
            self.assertEqual(packages.model_options(self.store, "clip", False), ["--tokenizers", original])

    def test_harfbuzz_companion_uses_verified_retained_bytes(self):
        archive = self.store / "original.zip"
        archive.write_bytes(b"archived package")
        digest = sha(archive)
        retained = self.store / (digest + ".zip")
        archive.rename(retained)
        info = {"name": "harfbuzz", "installed": False, "archive": str(archive), "archiveSha256": digest}
        with patch.object(packages, "reports", return_value={"harfbuzz": []}), \
                patch.object(packages, "current_report", return_value=("hb.json", info, info)):
            self.assertEqual(packages.harfbuzz_options(self.store), [
                "--harfbuzz-report", packages.ROOT / "dev/release-materials/provenance/hb.json",
                "--harfbuzz-archive", retained])
            retained.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "HarfBuzz ZIP"):
                packages.harfbuzz_options(self.store)
            info["installed"] = True
            with self.assertRaisesRegex(ValueError, "candidate receipt"):
                packages.harfbuzz_options(self.store)
        with self.assertRaisesRegex(ValueError, "only for icu"):
            packages.run_check(self.store, "embeddings", [], harfbuzz=True)

    def test_checker_exists_for_every_listed_package(self):
        names, _ = packages.inventory(packages.PROGRESS.read_text(encoding="utf-8-sig"))
        for name in names:
            with self.subTest(name=name):
                tool, _ = packages.checker(name)
                self.assertTrue(tool.is_file(), tool)

    def test_shared_checkers_receive_package_and_clean_on_failure(self):
        def fail(command, **kwargs):
            self.check_invocation(command, **kwargs)
            index = command.index("--work")
            self.assertEqual(command[index - 2:index], [packages.ROOT / "tools" / script, name])
            raise subprocess.CalledProcessError(1, command)

        for script, names in (("check_message_extlibs.py", ("nanomsg", "zeromq")),
                              ("check_ml_extlibs.py", ("libsvm", "hnswlib", "sentencepiece", "faiss"))):
            for name in names:
                with self.subTest(name=name), patch.object(packages.subprocess, "run", side_effect=fail):
                    with self.assertRaises(subprocess.CalledProcessError):
                        packages.run_check(self.store, name, [self.source])
                    self.assertFalse(self.work.exists())
                    self.assertEqual(set(self.store.iterdir()), {self.source, self.marker})

    def test_forward_linux_server_only_to_supported_checkers(self):
        def fail(command, **kwargs):
            self.check_invocation(command, **kwargs)
            self.assertEqual(command[command.index("--linux-server") + 1], self.marker.resolve())
            raise subprocess.CalledProcessError(1, command)

        with patch.object(packages.subprocess, "run", side_effect=fail):
            for name in ("etcd", "minio"):
                with self.assertRaises(subprocess.CalledProcessError):
                    packages.run_check(self.store, name, [self.source], linux_server=self.marker)
                self.assertFalse(self.work.exists())
            with self.assertRaisesRegex(ValueError, "linux-server"):
                packages.run_check(self.store, "sox", [], linux_server=self.marker)
        self.assertEqual(set(self.store.iterdir()), {self.source, self.marker})

    def test_failed_check_cleans_only_owned_work(self):
        def fail(command, **kwargs):
            self.check_invocation(command, **kwargs)
            raise subprocess.CalledProcessError(1, command)
        with patch.object(packages.subprocess, "run", side_effect=fail):
            with self.assertRaises(subprocess.CalledProcessError):
                packages.run_check(self.store, "sox", [self.source])
        self.assertFalse(self.work.exists())
        self.assertEqual(set(self.store.iterdir()), {self.source, self.marker})

    def test_keeps_one_matching_archive_and_small_record(self):
        def success(command, **kwargs):
            self.check_invocation(command, **kwargs)
            paths = []
            for run in ("first", "second"):
                root = self.work / run
                package = root / "extlibs/sox"
                shutil.copytree(packages.ROOT / "lib/bindings/sox", package)
                archive, _ = archive_package(package, root)
                paths.append(archive)
            report = {"name": "sox", "platform": "win_x64", "compiler": {}, "checks": ["check", "JIT", "AOT"],
                      "tests": [{"source": "fixture"}], "sources": tree(package), "installed": False, "builders": {},
                      "archive": str(paths[0]), "archiveSha256": sha(paths[0]),
                      "rebuild": {"archive": str(paths[1]), "archiveSha256": sha(paths[1])}}
            (self.work / "first/verification.json").write_text(json.dumps(report), encoding="utf-8")

        with patch.object(packages.subprocess, "run", side_effect=success), patch.object(packages, "compiler_identity", return_value={}):
            record = packages.run_check(self.store, "sox", [self.source])
        self.assertFalse(self.work.exists())
        report = json.loads(record.read_text(encoding="utf-8"))
        target = Path(report["retainedArchive"])
        self.assertEqual(set(self.store.iterdir()), {self.source, self.marker, target, record})
        self.assertEqual(sha(target), report["archiveSha256"])
        target.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "stored ZIP differs"):
            packages.retain("sox", report, target, self.store)
        self.assertEqual(target.read_bytes(), b"changed")


if __name__ == "__main__":
    unittest.main()
