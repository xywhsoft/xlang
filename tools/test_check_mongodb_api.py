"""Distinguish direct xlang declarations, SDK imports and unconfirmed entries."""
import unittest

from check_mongodb_api import catalog_evidence


class CatalogTest(unittest.TestCase):
    def setUp(self):
        self.entries = [dict(kind='FunctionDecl', header='bson.h', name='bson_' + item)
                        for item in ('new', 'copy', 'free', 'extra')]
        self.entries.append(dict(self.entries[1], header='other.h'))
        self.entries.append(dict(kind='EnumConstantDecl', name='bson_value', header='other.h'))

    def verify(self, text):
        result = catalog_evidence(self.entries, {'bson_new', 'bson_copy'}, text)
        self.assertEqual(result['names'], 4)
        self.assertEqual(result['directOnly'], ['bson_new'])
        self.assertEqual(result['directAndNative'], ['bson_copy'])
        self.assertEqual(result['nativeOnly'], ['bson_free'])
        self.assertEqual(result['unresolved'], ['bson_extra'])
        self.assertEqual(result['byHeader']['bson.h'],
                         dict(declared=4, direct=2, nativeOnly=1, unresolved=1))
        self.assertEqual(result['byHeader']['other.h']['direct'], 1)

    def test_pe(self):
        self.verify(b"""The Import Tables (interpreted .idata section contents)
    DLL Name: vendor.dll
        0012 0001 bson_extra
    DLL Name: libbson2.dll
        003c <none> 0003 bson_copy
        0042 0014 bson_free
The Export Tables
        004a 0002 bson_extra
""")

    def test_elf(self):
        self.verify(b"""  U bson_copy@BSON_2
  U bson_free
  U xl_bson_extra
  U bson_extra_long
""")

    def test_bad_input(self):
        with self.assertRaises(ValueError):
            catalog_evidence(self.entries, set(), b"unrecognized format")
        with self.assertRaises(ValueError):
            catalog_evidence(self.entries, {'bson_unknown'}, b"U bson_free")


if __name__ == '__main__':
    unittest.main()
