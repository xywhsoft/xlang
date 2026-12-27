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

    def test_fields_are_separate_from_getters_and_generic_calls(self):
        self.catalog['entries'] += [
            dict(category='standard', kind='method', name='Reader.strict',
                 signature='Reader.strict as bool = true'),
            dict(category='standard', kind='method', name='Reader.read',
                 signature='Reader.read<T>() as T'),
            dict(category='standard', kind='method', name='Reader.count',
                 signature='Reader.count() as int'),
        ]
        reader = dict(canonical='__class_handle<Reader>')
        source = 'r.strict = true; r.count; r.read::<int>(); x.strict'
        nodes = [
            self.node(1, 0, 'member', 'strict', 0, 8, targetSymbolId=0),
            self.node(2, 1, 'name', 'r', type=reader),
            self.node(3, 0, 'member', 'count', 17, 24, targetSymbolId=0),
            self.node(4, 3, 'name', 'r', type=reader),
            self.node(5, 0, 'call'),
            self.node(6, 5, 'generic_instant'),
            self.node(7, 6, 'member', 'read', 26, 32),
            self.node(8, 7, 'name', 'r', type=reader),
            self.node(9, 0, 'member', 'strict', 43, 51),
            self.node(10, 9, 'name', 'x', type=dict(canonical='var')),
        ]
        groups, _ = api.public_names(self.catalog)
        self.assertEqual(groups['standard.field'], {'Reader.strict'})
        self.assertNotIn('Reader.strict', groups['standard.method'])
        self.assertEqual(self.scan(source, nodes), [
            ('standard.field', 'Reader.strict', 2),
            ('standard.method', 'Reader.read', 2),
        ])
        nodes[2]['targetSymbolId'] = 15
        self.assertIn(('standard.method', 'Reader.count', 2), self.scan(source, nodes))

    def test_static_members_and_constructors_require_resolved_type_targets(self):
        self.catalog['entries'] += [
            dict(category='standard', kind='method', name='Reader.create'),
            dict(category='standard', kind='method', name='Reader.fromText'),
            dict(category='extension', kind='method', name='csv.Reader.create'),
        ]
        type_name = dict(canonical='type')
        reader = dict(canonical='__class_handle<Reader<int>>')
        imported = dict(canonical='__class_handle<__xl6_import_csv_Reader>')
        source = 'Reader::<int>(1); Reader.fromText(s); csv.open()'
        method = source.index('Reader.fromText')
        factory = source.index('csv.open')
        nodes = [
            self.node(1, 0, 'call', type=reader, targetSymbolId=8),
            self.node(2, 1, 'generic_instant'),
            self.node(3, 2, 'name', 'Reader', 0, 6, type=type_name),
            self.node(4, 0, 'call', type=reader, targetSymbolId=9),
            self.node(5, 4, 'member', 'fromText', method, method + len('Reader.fromText')),
            self.node(6, 5, 'name', 'Reader', type=type_name),
            self.node(7, 0, 'call', type=imported, targetSymbolId=10),
            self.node(8, 7, 'name', '__xl6_import_csv_open', factory, factory + len('csv.open')),
        ]
        self.assertEqual(self.scan(source, nodes), [
            ('extension.function', 'csv.open', 2),
            ('standard.method', 'Reader.create', 2),
            ('standard.method', 'Reader.fromText', 2),
        ])
        nodes[0]['targetSymbolId'] = 0
        nodes[5]['type'] = dict(canonical='var')
        self.assertEqual(self.scan(source, nodes),
                         [('extension.function', 'csv.open', 2)])

    def test_markdown_prefers_short_lessons_and_links_the_first_use(self):
        paths = ['stdlib/tea #1.xl', 'extlibs/short.xl', 'stdlib/b.xl', 'stdlib/c.xl', 'stdlib/d.xl']
        for path, size in zip(paths, [9, 1, 20, 14, 12]):
            source = self.root / path
            source.parent.mkdir(exist_ok=True)
            source.write_bytes(b'x' * size)
        lessons = [dict(path=path, title='短课 [a] | b' if i == 0 else path)
                   for i, path in enumerate(paths)]
        calls = [path + ':8' for path in reversed(paths)] + [paths[0] + ':3']
        report = dict(platform='win_x64', checked=paths, otherPlatform=['elsewhere.xl'],
                      errors={'large.xl': 'too large'},
                      groups={'standard.method': dict(found={'Reader.next': calls}),
                              'extension.function': dict(found={'csv.open': [paths[1] + ':5']})})
        with patch.object(api, 'SOURCE', self.root):
            page = api.markdown_index(report, lessons, self.root / 'out' / 'api.md')
        self.assertIn('已索引 5 课，其他平台 1 课，未能索引 1 课', page)
        self.assertIn(r'短课 \[a\] \| b（第 3 行）](../stdlib/tea%20%231.xl#L3)', page)
        self.assertIn('../extlibs/short.xl#L5', page)
        self.assertNotIn('short.xl#L8', page)
        self.assertNotIn('b.xl#L8', page)
        self.assertNotIn('%231.xl#L8', page)
        self.assertLess(page.index('d.xl#L8'), page.index('c.xl#L8'))

    def test_unindexed_sources_link_to_lessons_without_claiming_api_usage(self):
        paths = ['extlibs/ui/first #1.xl', 'extlibs/ui/second.xl', 'stdlib/io/other.xl']
        lessons = [dict(path=paths[0], title='绘制 [图形]', graphics='desktop'),
                   dict(path=paths[1], title='取回数据', localService='db'),
                   dict(path=paths[2], title='读取文件', platforms=['linux_x64'])]
        report = dict(platform='win_x64', checked=[], otherPlatform=[paths[2]],
                      errors={paths[1]: 'sensitive diagnostic', paths[0]: 'semantic index exceeds byte limit'},
                      groups={'extension.function': dict(found={})})
        with patch.object(api, 'SOURCE', self.root):
            page = api.markdown_index(report, lessons, self.root / 'out' / 'guide.md')
        self.assertEqual(page.count('### `extlibs/ui`'), 1)
        self.assertLess(page.index('绘制'), page.index('取回'))
        self.assertIn(r'[绘制 \[图形\]](../extlibs/ui/first%20%231.xl)', page)
        self.assertIn('语义索引超出大小限制，需要图形环境', page)
        self.assertIn('未能索引，需要本地服务 db', page)
        self.assertIn('适用平台 linux_x64', page)
        self.assertNotIn('sensitive diagnostic', page)
        self.assertNotIn('#L', page)
        self.assertIn('没有匹配到公开名称', page)

    def test_empty_markdown_still_reports_index_errors(self):
        report = dict(platform='linux_x64', checked=[], otherPlatform=[], errors={'a.xl': 'limit'},
                      groups={'standard.field': dict(found={})})
        page = api.markdown_index(report, [], self.root / 'api.md')
        self.assertIn('未能索引 1 课', page)
        self.assertIn('没有匹配到公开名称', page)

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
