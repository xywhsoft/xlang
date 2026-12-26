"""Exercise the API index without a compiler or a platform SDK."""

from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import learning_api_index as api


class IndexTests(unittest.TestCase):
    def setUp(self):
        workspace = TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.root = Path(workspace.name)
        self.source = self.root / 'lesson.xl'
        self.catalog = dict(format='xlang-command-catalog-1', entries=[
            dict(category='standard', kind='function', name='string.format'),
            dict(category='standard', kind='function', name='string.format'),
            dict(category='standard', kind='function', name='array.sort'),
            dict(category='standard', kind='type', name='Reader'),
            dict(category='standard', kind='method', name='Reader.next'),
            dict(category='extension', kind='type', name='csv.Reader'),
            dict(category='extension', kind='function', name='csv.open'),
            dict(category='extension', kind='method', name='csv.Reader.next'),
            dict(category='extension', kind='method', name='csv.Reader.count'),
        ])

    def scan(self, text, nodes):
        self.source.write_bytes(text.encode('utf-8-sig'))
        result = dict(ok=True, semanticIndex=dict(complete=True, offsetEncoding='utf-8-after-bom', nodes=nodes),
                      sourceReport=dict(files=[dict(path='dependency.xl'), dict(path=str(self.source))]))
        return api.references(result, self.source, api.public_names(self.catalog))

    def node(self, id, parent, kind, text='', start=0, end=0, **extra):
        return dict(id=id, parent=parent, kind=kind, text=text, sourceId=2,
                    range=dict(startOffset=start, endOffset=end, startLine=2), **extra)

    def test_only_entry_calls_count_and_overloads_share_a_name(self):
        prefix = '// 茶 string.format(42)\n'
        pos = len(prefix.encode('utf-8'))
        text = prefix + 'array.sort::<int>(items, compare)'
        nodes = [
            self.node(1, 0, 'call'),
            self.node(2, 1, 'generic_instant'),
            self.node(3, 2, 'name', '__xl_std_array_sort', pos, pos + 10),
            self.node(4, 1, 'list'),
            self.node(5, 4, 'name', '__xl_std_string_format', 7, 20),
            dict(self.node(6, 0, 'call'), sourceId=1),
            dict(self.node(7, 6, 'name', '__xl_std_string_format', 7, 20), sourceId=1),
        ]
        self.assertEqual(self.scan(text, nodes), [('standard.function', 'array.sort', 2)])
        self.assertEqual(len(api.public_names(self.catalog)[0]['standard.function']), 2)

    def test_extension_receivers_disambiguate_methods_and_properties(self):
        reader = dict(canonical='__class_handle<__xl6_import_csv_Reader>')
        nodes = [
            self.node(1, 0, 'call'),
            self.node(2, 1, 'name', '__xl6_import_csv_open', 1, 9),
            self.node(3, 0, 'call'),
            self.node(4, 3, 'member', 'next', 13, 19),
            self.node(5, 4, 'name', 'r', type=reader),
            self.node(6, 0, 'member', 'count', 23, 30, targetSymbolId=4),
            self.node(7, 6, 'name', 'r', type=reader),
        ]
        self.assertEqual(self.scan('\ncsv.open(); r.next(); r.count', nodes), [
            ('extension.function', 'csv.open', 2),
            ('extension.method', 'csv.Reader.count', 2),
            ('extension.method', 'csv.Reader.next', 2),
        ])

    def test_partial_index_identifies_failed_and_skipped_sources(self):
        lessons = [dict(path='a.xl'), dict(path='b.xl'), dict(path='c.xl', platforms=[])]
        with patch.object(api, 'inspect_lesson', side_effect=[
            [('standard.function', 'string.format', 7)], ValueError('too large')
        ]):
            report = api.build_index(self.root, lessons, self.catalog)
        self.assertEqual(report['checked'], ['a.xl'])
        self.assertEqual(report['errors'], {'b.xl': 'too large'})
        self.assertEqual(report['otherPlatform'], ['c.xl'])
        self.assertEqual(report['groups']['standard.function'],
                         dict(found={'string.format': ['a.xl:7']}, unmatched=['array.sort']))


if __name__ == '__main__':
    unittest.main()
