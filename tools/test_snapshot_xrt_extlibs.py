"""Keep the original XRT migration set stable when the upstream repository grows."""

import hashlib
import io
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import snapshot_xrt_extlibs as snapshot


class ProductTrees(unittest.TestCase):
    def trees(self, count=25, extra=()):
        names = [f"p{n}" for n in range(count)] + ["xruntime", *extra]
        entries = "".join(f"040000 tree {n:040x}\t{name}\0" for n, name in enumerate(names))
        entries += "100644 blob " + "a" * 40 + "\tREADME.md\0"
        with patch.object(snapshot, "git", return_value=entries.encode()):
            return snapshot.product_trees(None, "revision")

    def test_optional_codec_does_not_replace_a_package(self):
        previous = self.trees()
        self.assertEqual(len(previous), 25)
        self.assertNotIn("xruntime", previous)
        self.assertEqual(self.trees(extra=("xcp936",)), previous)
        with self.assertRaisesRegex(ValueError, "found 24"):
            self.trees(24, ("xcp936",))

    def test_unreviewed_directory_requires_a_scope_decision(self):
        with self.assertRaisesRegex(ValueError, "found 26"):
            self.trees(extra=("xcp936", "xother"))


class CompareInputs(unittest.TestCase):
    def setUp(self):
        self.entry = dict(tree="a", implementationHeader="one", declarationHeader="two")
        self.locked = dict(revision="old", products={"xa": self.entry, "xb": self.entry}, rootLicense="license")
        self.current = dict(self.locked, revision="new")
        core = patch.object(snapshot, "read_blobs", side_effect=lambda _, ref, paths: {paths[0]: ref.encode()})
        core.start()
        self.addCleanup(core.stop)

    def compare(self, **changes):
        with patch.object(snapshot, "collect", return_value=self.locked):
            return snapshot.compare_inputs(None, self.locked, dict(self.current, **changes))

    def test_core_header_is_separate(self):
        result = self.compare()
        self.assertTrue(result["extensionsMatch"])
        self.assertEqual((result["matchingProducts"], result["matchingHeaders"]), (2, 4))
        core = result["coreHeaderSha256"]
        self.assertNotEqual(core["locked"], core["compared"])

    def test_changed_tree_headers_and_scope(self):
        result = self.compare(products={"xa": dict(self.entry, tree="b", declarationHeader="new"), "xc": self.entry})
        self.assertFalse(result["extensionsMatch"])
        self.assertEqual(result["matchingHeaders"], 1)
        self.assertEqual(result["changed"], {"xa": ["declarationHeader", "tree"]})
        self.assertEqual((result["removed"], result["added"]), (["xb"], ["xc"]))
        shared = self.compare(rootLicense="other")
        self.assertFalse(shared["extensionsMatch"])
        self.assertEqual(shared["sharedChanges"], ["rootLicense"])

    def manifest(self, before, after):
        blobs = {"old": json.dumps(before).encode(), "new": json.dumps(after, indent=2).encode()}
        for record in (self.locked, self.current):
            digest = hashlib.sha256(blobs[record["revision"]]).hexdigest()
            record["coreManifest"] = dict(path=snapshot.MANIFEST, sha256=digest)

        def read(_, ref, paths):
            return {p: blobs[ref] if p == snapshot.MANIFEST else b"header" for p in paths}

        with patch.object(snapshot, "read_blobs", side_effect=read):
            result = self.compare()
        self.assertFalse(result["extensionsMatch"])
        self.assertEqual(result["sharedChanges"], ["coreManifest"])
        self.assertEqual(result["matchingProducts"], 2)
        return result["coreManifestDelta"]

    def test_example_move_remains_a_shared_input_change(self):
        a, b = dict(name="a", examples=["demo.c"]), dict(name="b", examples=[])
        delta = self.manifest(dict(modules=[a, b]), dict(modules=[dict(a, examples=[]), dict(b, examples=["demo.c"])]))
        self.assertTrue(delta["examplesOnly"])
        self.assertEqual(delta["changed"], {"a": ["examples"], "b": ["examples"]})
        self.assertEqual(delta["examples"]["a"], dict(before=["demo.c"], after=[]))
        self.assertEqual(delta["examples"]["b"], dict(before=[], after=["demo.c"]))

    def test_format_order_scope_and_module_changes_are_not_examples_only(self):
        a, b = dict(name="a", examples=["demo.c"]), dict(name="b")
        before = dict(schema=1, modules=[a, b])
        edited = dict(a, examples=[])
        for after in [before, dict(before, modules=[b, edited]), dict(before, modules=[edited]),
                      dict(before, modules=[edited, b, dict(name="c")]), dict(schema=True, modules=[edited, b]),
                      dict(before, modules=[edited, dict(b, optional=None)]),
                      dict(before, modules=[dict(edited, depends=["b"]), b])]:
            with self.subTest(after=after):
                self.assertFalse(self.manifest(before, after)["examplesOnly"])

    def test_invalid_core_manifest_cannot_hide_module_differences(self):
        a = dict(name="a")
        for modules in [[a, a], [{}], [dict(a, examples="bad")], [dict(a, examples=[None])], {}]:
            with self.subTest(modules=modules), self.assertRaises(ValueError):
                self.manifest(dict(modules=[a]), dict(modules=modules))
        bad = dict(revision="old", coreManifest=dict(path=snapshot.MANIFEST, sha256="wrong"))
        with self.assertRaisesRegex(ValueError, "digest"):
            snapshot.core_manifest_delta(None, bad, bad)

    def test_mislabelled_baseline_is_rejected(self):
        with patch.object(snapshot, "collect", return_value=self.current):
            with self.assertRaisesRegex(ValueError, "recorded revision"):
                snapshot.compare_inputs(None, self.locked, self.current)

    def test_compare_never_rewrites_and_drift_exits_nonzero(self):
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "locked.json"
            original = json.dumps(self.locked).encode()
            path.write_bytes(original)
            argv = ["snapshot", "--xrt", tmp, "--out", str(path), "--compare"]
            for mismatch in (False, True):
                current = dict(self.current, rootLicense="other") if mismatch else self.current
                with patch.object(sys, "argv", argv), patch.object(sys, "stdout", io.StringIO()) as output, \
                        patch.object(snapshot, "collect", side_effect=[current, self.locked]):
                    if mismatch:
                        with self.assertRaises(SystemExit) as error:
                            snapshot.main()
                        self.assertEqual(error.exception.code, 1)
                    else:
                        snapshot.main()
                    self.assertEqual(json.loads(output.getvalue())["extensionsMatch"], not mismatch)
                    self.assertEqual(path.read_bytes(), original)


if __name__ == "__main__":
    unittest.main()
