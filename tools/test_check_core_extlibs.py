"""No compiler outputs, unpacked copies, or second ZIP should survive the combined check."""
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import check_core_extlibs as core


class CoreWorkspaceTests(unittest.TestCase):
    def test_failure_and_cancellation_only_remove_owned_scratch(self):
        for failure in (RuntimeError, KeyboardInterrupt):
            for step in ("stage_packages", "exercise"):
                with self.subTest(step=step, failure=failure), tempfile.TemporaryDirectory() as root:
                    store = Path(root).resolve()
                    keep = store / "shared"
                    keep.mkdir()
                    with patch.object(core, "stage_packages", return_value={}) as stage, \
                            patch.object(core, "exercise") as check:
                        affected = stage if step == "stage_packages" else check
                        affected.side_effect = failure
                        with self.assertRaises(failure):
                            core.verify_in_temp(store, "vectors")
                    self.assertEqual(list(store.iterdir()), [keep])

    def test_repeated_checks_reuse_only_the_verified_archive(self):
        def stage(folder, suite):
            self.assertEqual(suite, "vectors")
            member = "xlang.package.json"
            data = b'{"name":"sample"}'
            first, second = folder / "a.zip", folder / "b.zip"
            with zipfile.ZipFile(first, "w") as archive:
                archive.writestr(zipfile.ZipInfo("extlibs/sample/" + member), data)
            second.write_bytes(first.read_bytes())
            (folder / "compiled.exe").write_bytes(b"temporary")
            return {"packages": {"sample": {
                "sources": {member: hashlib.sha256(data).hexdigest()},
                "archive": first.as_posix(), "archiveSha256": hashlib.sha256(first.read_bytes()).hexdigest(),
                "rebuild": second.as_posix()}}}

        with tempfile.TemporaryDirectory() as root, patch.object(core, "stage_packages", stage), \
                patch.object(core, "exercise") as exercise:
            store = Path(root).resolve()
            for _ in range(2):
                receipt = core.verify_in_temp(store, "vectors")
                result = json.loads(receipt.read_text(encoding="utf-8"))
                self.assertTrue(result["scratchRemoved"])
                package = result["packages"]["sample"]
                self.assertFalse(Path(package["archive"]).parent.exists())
                self.assertTrue(Path(package["retainedArchive"]).is_file())
            self.assertEqual(exercise.call_count, 2)
            self.assertEqual(sorted(p.suffix for p in store.iterdir()), [".json", ".json", ".zip"])

    def test_all_vector_examples_and_tests_discovered(self):
        with tempfile.TemporaryDirectory() as root:
            actual = {source for source, *_ in core.vector_cases(Path(root))}
        expected = {source for name in ("embeddings", "vectordb") for part in ("test", "examples")
                    for source in (core.PACKAGES / name / part).glob("*.xl")}
        self.assertTrue(expected)
        self.assertFalse(expected - actual)


if __name__ == "__main__":
    unittest.main()
