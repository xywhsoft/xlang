import unittest

if __package__:
    from .check_mongodb_exports import classify, exports
else:
    from check_mongodb_exports import classify, exports


class TestMongoExports(unittest.TestCase):
    def test_pe(self):
        text = """file format pei-x86-64
The Import Tables
  100000 1234 bson_new
[Ordinal/Name Pointer] Table -- Ordinal Base 1
        Ordinal Hint Name
    [   0] +base[   1]  000a bson_init
    [  11] bson_strerror_r

    [  12] not_an_export
"""
        self.assertEqual(exports(text.replace('\n', '\r\n'), True), {'bson_init', 'bson_strerror_r'})

    def test_elf(self):
        text = """file format elf64-x86-64
DYNAMIC SYMBOL TABLE:
0000001 g    DF .text 000001 Base bson_init
0000002 w    DF .text 000002 LIB_2 bson_read
0000003 g    DF .text 000002 (LIB_1) bson_old
0000004 g    DF .text 000002 .hidden bson_private
0000005 g    DO .data 000002 Base bson_data
0000000      DF *UND* 000000 Base bson_import
"""
        self.assertEqual(exports(text, False), {'bson_init', 'bson_read'})

    def test_bad_format(self):
        for mode in [False, True]:
            for text in ['', 'file format elf64-x86-64', 'file format pei-x86-64',
                         'file format elf64-x86-64\nDYNAMIC SYMBOL TABLE:\n']:
                with self.assertRaises(ValueError):
                    exports(text, mode)

    def test_missing_names_stay_in_their_groups(self):
        report = {'reviewGroups': {'pending': ['bson_init', 'old_alias']}}
        surface = dict(directOnly=['read'], nativeOnly=[], directAndNative=[])
        api = dict(catalogEvidence=surface, bconExtraction={'paths': {}},
                   vectorInlineEvidence={'paths': {}}, numericInlineEvidence={'paths': {}},
                   readerErrorEvidence={'paths': {'clear': ['entry', 'clear']}})
        names = ['read', 'clear', 'bson_init', 'old_alias']
        results = classify(report, api, names, {'absent': ['clear', 'old_alias']})
        self.assertEqual(results['pending'], {'exported': 1, 'missing': ['old_alias']})
        self.assertEqual(results['inlinePaths'], {'exported': 0, 'missing': ['clear']})
        with self.assertRaises(ValueError):
            classify(report, api, names, {'absent': ['other']})
        report['reviewGroups']['pending'].append('clear')
        with self.assertRaises(ValueError):
            classify(report, api, names, {'absent': []})


if __name__ == '__main__':
    unittest.main()
