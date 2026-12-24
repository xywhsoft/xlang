"""Keep the original XRT migration set stable when the upstream repository grows."""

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


if __name__ == "__main__":
    unittest.main()
