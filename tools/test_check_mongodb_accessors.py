import json
from pathlib import Path
import tempfile
import unittest

try:
    from . import check_mongodb_accessors as check
except ImportError:
    import check_mongodb_accessors as check


class AccessorFixture(unittest.TestCase):
    def setUp(self):
        self.source = check.TEST.read_text(encoding='utf-8')
        self.pairs = check.calls(self.source)
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.manifest = Path(tmp.name) / 'manifest.json'
        self.manifest.write_bytes(b'{}')
        self.api = self.manifest.with_name('api.json')
        self.imports = sorted(set(self.pairs.values()))
        self.review = dict(manifestSha256=check.sha(self.manifest), relatedCalls=self.pairs.copy(),
                           reviewGroups={'checkedVariant': sorted(self.pairs)})
        self.rewrite()

    def rewrite(self):
        data = dict(catalogEvidence=dict(directOnly=self.imports, directAndNative=[], nativeOnly=[]),
                    bconExtraction=dict(unresolvedAfterExtraction=sorted(self.pairs)),
                    native_sha256={'libbson': 'example'})
        self.api.write_bytes(json.dumps(data).encode())
        self.review['apiSha256'] = check.sha(self.api)

    def verify(self):
        return check.compare_review(self.pairs, self.review, self.api, self.manifest)

    def test_types_and_lengths(self):
        self.assertEqual(len(self.pairs), 19)
        self.assertEqual(len(self.imports), 18)
        self.assertEqual(self.pairs['bson_iter_utf8_len_unsafe'], 'bson_iter_utf8')
        self.assertEqual(self.verify(), {'libbson': 'example'})

    def test_missing_call(self):
        for name in ('bson_iter_double_unsafe', 'bson_oid_equal'):
            with self.assertRaises(ValueError):
                check.calls(self.source.replace(name + '(', 'omitted('))

    def test_changed_review(self):
        self.review['relatedCalls']['bson_iter_code_unsafe'] = 'bson_iter_utf8'
        with self.assertRaises(ValueError):
            self.verify()

    def test_lost_import_and_double_count(self):
        self.imports.remove('bson_oid_copy')
        self.rewrite()
        with self.assertRaises(ValueError):
            self.verify()
        self.imports.extend(['bson_oid_copy', 'bson_oid_copy_unsafe'])
        self.rewrite()
        with self.assertRaises(ValueError):
            self.verify()

    def test_changed_input(self):
        for file in (self.api, self.manifest):
            original = file.read_bytes()
            file.write_bytes(original + b' ')
            with self.assertRaises(ValueError):
                self.verify()
            file.write_bytes(original)


if __name__ == '__main__':
    unittest.main()
