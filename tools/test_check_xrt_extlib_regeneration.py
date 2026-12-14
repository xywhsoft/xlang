"""Keep upstream changes distinct from stale generated XRT headers."""

from copy import deepcopy
import hashlib
import unittest
from unittest.mock import patch

import check_xrt_extlib_regeneration as check


class CompareBaseline(unittest.TestCase):
    text = "XREDIS_API bool xredisPoolClose(xredispool* Pool);\n"

    def setUp(self):
        self.old = {"revision": "previous", "coreManifest": {}, "rootLicense": {},
                    "products": {"xredis": {"tree": "one", "implementationHeader": {},
                                              "declarationHeader": {"path": "api.h", "sha256": self.digest(self.text)}}}}
        self.new = deepcopy(self.old)
        self.new["revision"] = "current"
        self.entry = self.new["products"]["xredis"]

    @staticmethod
    def digest(text):
        return hashlib.sha256(text.encode()).hexdigest()

    def compare(self, text=None):
        declarations = {}
        if text is not None:
            self.entry["declarationHeader"]["sha256"] = self.digest(text)
            declarations["xredis"] = text
        with patch.object(check, "read_blobs", return_value={"api.h": self.text.encode()}) as read:
            result = check.compare_baseline(None, self.old, self.new, declarations)
        if text is None:
            read.assert_not_called()
        else:
            read.assert_called_once_with(None, "previous", ["api.h"])
        return result

    def test_documentation_or_implementation_only(self):
        self.entry.update(tree="two", implementationHeader={"sha256": "new"})
        self.new["coreManifest"] = {"sha256": "core"}
        result = self.compare()
        self.assertTrue(result["coreManifestChanged"])
        self.assertFalse(result["rootLicenseChanged"])
        self.assertEqual(result["products"], {"xredis": {"changedInputs": ["implementationHeader", "tree"]}})

    def test_shifted_lines(self):
        delta = self.compare("\n" + self.text)["products"]["xredis"]
        self.assertEqual(delta["declarations"], {})
        self.assertEqual(delta["changedInputs"], ["declarationHeader"])

    def test_changed_signature(self):
        delta = self.compare(self.text.replace("bool", "void"))["products"]["xredis"]
        self.assertEqual(delta["declarations"]["functions"]["changed"], ["xredisPoolClose"])

    def test_reject_stale_hash(self):
        self.old["products"]["xredis"]["declarationHeader"]["sha256"] = "stale"
        with self.assertRaisesRegex(ValueError, "stale declaration hash"):
            self.compare("\n" + self.text)

    def test_reject_changed_product_set(self):
        self.new["products"].clear()
        with self.assertRaisesRegex(ValueError, "extension set"):
            self.compare()


if __name__ == "__main__":
    unittest.main()
