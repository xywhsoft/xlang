"""Distinguish direct xlang declarations, SDK imports and unconfirmed entries."""
import unittest

from check_mongodb_api import (ENDIAN_READERS, ID_LIST_READERS, INDEX_READERS, catalog_evidence,
                               signature, vector_inline_paths, verify_endian_readers, verify_id_list,
                               OIDC_BRIDGE, OIDC_IMPORTS, oidc_evidence,
                               verify_index_readers)


class OidcTest(unittest.TestCase):
    def test_sync_scope_and_context(self):
        attrs = '@c_sync_callback(1,-1,-1,"first","mongodb_binding_abi.h")'
        args = 'point owner, _OidcDispatch invoke'
        self.assertEqual(signature(attrs, args, 'c_int'), 'int (*)(void*, XlOidcDispatch, void*)')
        for bad in ('', attrs.replace('first', 'last'), attrs.replace('-1,-1', '-1,0')):
            with self.assertRaises(ValueError):
                signature(bad, args, 'c_int')
        with self.assertRaises(ValueError):
            signature(attrs, args, 'bool')

    def test_all_oidc_entry_points(self):
        self.assertEqual(len(OIDC_BRIDGE), 12)
        self.assertEqual(len(oidc_evidence(OIDC_BRIDGE, OIDC_IMPORTS)), 18)
        for name in OIDC_BRIDGE | OIDC_IMPORTS:
            with self.assertRaisesRegex(ValueError, name):
                oidc_evidence(OIDC_BRIDGE - {name}, OIDC_IMPORTS - {name})


class FieldRangesTest(unittest.TestCase):
    def test_index_result(self):
        args = '_Bson source, int64 limit'
        attrs = '@c_const(0) @c_outputs(-1,2)'
        self.assertEqual(signature(attrs, args, '(c_int,point)'), 'int (*)(const bson_t*, int64_t, void**)')
        for invalid in (attrs.replace('-1,2', '-1,1'), attrs.replace('@c_const(0)', '')):
            with self.assertRaises(ValueError):
                signature(invalid, args, '(c_int,point)')
        with self.assertRaises(ValueError):
            signature(attrs, args.replace('int64', 'c_int'), '(c_int,point)')

    def test_index_inline_edges(self):
        paths = {}
        for name, entries in INDEX_READERS.items():
            helper = f'bson_iter_{name}_unsafe'
            tail = ['index_seek', helper] if name == 'type' else [helper]
            paths[helper] = ['xl_bson_index_' + min(entries), *tail]
        self.assertEqual(len(paths), 13)
        verify_index_readers(paths)
        for name in paths:
            with self.assertRaisesRegex(ValueError, name):
                verify_index_readers({**paths, name: ['xl_bson_type', name]})
            with self.assertRaisesRegex(ValueError, name):
                verify_index_readers({k: v for k, v in paths.items() if k != name})
        del paths['bson_iter_type_unsafe'][1]
        with self.assertRaisesRegex(ValueError, 'bson_iter_type_unsafe'):
            verify_index_readers(paths)

    def test_id_list_output(self):
        args = 'bytes packed, bool hex'
        attrs = '@c_bytes_view(0) @c_outputs(-1,2)'
        self.assertEqual(signature(attrs, args, '(c_int,point)'), 'int (*)(xbytesview, bool, void**)')
        for invalid in (attrs.replace('-1,2', '-1,1'), attrs.replace('(0)', '(1)')):
            with self.assertRaises(ValueError):
                signature(invalid, args, '(c_int,point)')
        with self.assertRaises(ValueError):
            signature(attrs, args.replace('bool', 'c_int'), '(c_int,point)')

    def test_id_list_inline_edges(self):
        paths = {name: [min(roots), name] for name, roots in ID_LIST_READERS.items()}
        self.assertEqual(len(paths), 6)
        verify_id_list(paths)
        paths['bson_oid_compare_unsafe'][0] = 'xl_bson_ids_new'
        verify_id_list(paths)
        for name in paths:
            with self.assertRaisesRegex(ValueError, name):
                verify_id_list({**paths, name: ['xl_bson_id_copy', name]})
            with self.assertRaisesRegex(ValueError, name):
                verify_id_list({k: v for k, v in paths.items() if k != name})

    def test_binary_view_widths(self):
        args = 'bytes data, int64 offset, bool bigEndian'
        for value, native in [('uint64', 'uint64_t'), ('c_uint', 'unsigned int'),
                              ('c_float', 'float'), ('c_double', 'double')]:
            self.assertEqual(signature('@c_bytes_view(0)', args, value),
                             f'{native} (*)(xbytesview, int64_t, bool)')
        with self.assertRaises(ValueError):
            signature('@c_bytes_view(1)', args, 'c_float')

    def test_binary_view_inline_edges(self):
        paths = {helper: [root, helper] for helper, root in ENDIAN_READERS.items()}
        self.assertEqual(len(paths), 5)
        verify_endian_readers(paths)
        paths['__bson_double_swap_slow'][0] = 'xl_bson_read_f32'
        with self.assertRaisesRegex(ValueError, 'xl_bson_read_f64'):
            verify_endian_readers(paths)
        del paths['__bson_double_swap_slow']
        with self.assertRaisesRegex(ValueError, 'xl_bson_read_f64'):
            verify_endian_readers(paths)

    def test_archive_reader_outputs(self):
        outputs = '@c_outputs(-1,2,3,4)'
        args = 'string path, c_int limit'
        result = '(c_int,point,int64,int64)'
        self.assertEqual(signature(outputs, args, result),
                         'int (*)(const char*, int, void**, int64_t*, int64_t*)')
        with self.assertRaises(ValueError):
            signature('@c_outputs(-1,2,4,3)', args, result)
        with self.assertRaises(ValueError):
            signature(outputs, 'string path, int64 limit', result)

    def test_tls_client_output(self):
        settings = 'point uri, point api, bool pooled, string ca, string directory, string revocations'
        self.assertEqual(signature('@c_outputs(-1,6)', settings, '(c_int,point)'),
                         'int (*)(void*, void*, bool, const char*, const char*, const char*, void**)')
        with self.assertRaisesRegex(ValueError, 'TLS client'):
            signature('@c_outputs(-1,5)', settings, '(c_int,point)')
        with self.assertRaisesRegex(ValueError, 'TLS client'):
            signature('@c_outputs(-1,6)', settings.replace('bool', 'c_int'), '(c_int,point)')

    def test_scoped_stream_callback(self):
        attrs = '@c_sync_callback(1,-1,-1,"first","mongodb_binding_abi.h")'
        params = 'point client, _StreamDispatch invoke'
        self.assertEqual(signature(attrs, params, 'c_int'), 'int (*)(void*, XlStreamDispatch, void*)')
        for invalid in ('', attrs.replace('1,-1,-1', '1,-1,0'), attrs.replace('"first"', '"last"')):
            with self.assertRaises(ValueError):
                signature(invalid, params, 'c_int')
        with self.assertRaises(ValueError):
            signature(attrs, params, 'bool')
        with self.assertRaises(ValueError):
            signature(attrs, 'c_int id, _StreamDispatch invoke', 'c_int')

    def test_bounded_string_buffers(self):
        span = '@c_span(1,"char*","size_t")'
        fields = 'string pattern, c_int kind, string text, int64 value, c_double number'
        self.assertEqual(signature(span, 'string text, Buffer dst', 'c_int'),
                         'int (*)(const char*, char*, size_t)')
        self.assertEqual(signature(span.replace('(1,', '(5,'), fields + ', Buffer dst', 'c_int'),
                         'int (*)(const char*, int, const char*, int64_t, double, char*, size_t)')
        self.assertEqual(signature('@c_outputs(-1,5)', fields, '(c_int,point)'),
                         'int (*)(const char*, int, const char*, int64_t, double, void**)')
        with self.assertRaises(ValueError):
            signature('@c_outputs(-1,2)', fields, '(c_int,point)')
        with self.assertRaises(ValueError):
            signature(span, fields + ', Buffer dst', 'c_int')
        with self.assertRaises(ValueError):
            signature(span, 'string text, Buffer dst, string extra', 'c_int')

    def test_writable_reader_diagnostics(self):
        result = '(c_int,point,c_uint,c_uint)'
        attrs = '@c_span(1,"char*","size_t") @c_outputs(-1,3,4,5)'
        self.assertEqual(signature(attrs, 'string path, Buffer msg', result),
                         'int (*)(const char*, char*, size_t, void**, unsigned int*, unsigned int*)')
        self.assertEqual(signature('@c_span(3,"char*","size_t") @c_outputs(-1,5,6,7)',
                                   'string path, c_int limit, int64 offset, Buffer msg', result),
                         'int (*)(const char*, int, int64_t, char*, size_t, void**, unsigned int*, unsigned int*)')
        for failed in (attrs.replace('char*', 'const char*'), attrs.replace('span(1', 'span(0'),
                       attrs.replace('-1,3,4,5', '-1,2,3,4')):
            with self.assertRaises(ValueError):
                signature(failed, 'string path, Buffer msg', result)

    def test_driver_wait_snapshot(self):
        result = '(c_int,int64,int64,int64,int64,int64,int64,int64)'
        self.assertEqual(signature('@c_outputs(-1,2,3,4,5,6,7,8)', 'point connection, bool reset', result),
                         'int (*)(void*, bool, int64_t*, int64_t*, int64_t*, int64_t*, int64_t*, int64_t*, int64_t*)')

    def test_consuming_wire_output(self):
        self.assertEqual(signature('@c_outputs(-1,1,2)', '_Bson doc', '(c_int,point,c_uint)'),
                         'int (*)(bson_t*, void**, unsigned int*)')

    def test_owned_utf8_copy(self):
        self.assertEqual(signature('@c_const(0) @c_outputs(1,2)', '_Iter field', '(point,c_uint)'),
                         'void (*)(const bson_iter_t*, void**, unsigned int*)')

    def test_bson_batch(self):
        self.assertEqual(signature('', 'point batch, _Bson doc, bool transfer', 'c_int'),
                         'int (*)(void*, bson_t*, bool)')
        self.assertEqual(signature('', 'point batch, c_int index, _Bson target', 'c_int'),
                         'int (*)(void*, int, bson_t*)')

    def test_bcon_extraction(self):
        self.assertEqual(signature('@c_const(1)', '_Bson source, _Bson shape, _Bson target, c_uint limit', 'c_int'),
                         'int (*)(bson_t*, const bson_t*, bson_t*, unsigned int)')

    def test_staged_field_writer(self):
        attr = '@c_sync_callback(1,-1,-1,"first","mongodb_binding_abi.h")'
        self.assertEqual(signature(attr, '_Bson target, _BsonVisitor write', 'c_int'),
                         'int (*)(bson_t*, XlBsonVisitor, void*)')
        with self.assertRaises(AssertionError):
            signature(attr, '_Bson target, _BsonRead write', 'c_int')

    def test_indexed_array_writer(self):
        attr = '@c_sync_callback(3,-1,-1,"first","mongodb_binding_abi.h")'
        self.assertEqual(signature(attr, '_Bson? target, _ArrayNative? parent, string key, _BsonVisitor write', 'bool'),
                         'bool (*)(bson_t*, bson_array_builder_t*, const char*, XlBsonVisitor, void*)')
        with self.assertRaises(AssertionError):
            signature(attr, '_Bson? target, _ArrayNative? parent, string key, _BsonRead write', 'bool')

    def test_bson_replacement_diagnostics(self):
        result = '(c_int,c_uint,c_uint,point)'
        self.assertEqual(signature('@c_span(1,"const char*","size_t") @c_outputs(-1,3,4,5)',
                                   '_Bson doc, string json', result),
                         'int (*)(bson_t*, const char*, size_t, unsigned int*, unsigned int*, void**)')
        self.assertEqual(signature('@c_bytes_view(1) @c_outputs(-1,2,3,4)',
                                   '_Bson doc, bytes wire', result),
                         'int (*)(bson_t*, xbytesview, unsigned int*, unsigned int*, void**)')

    def test_ascii_integer_status_and_outputs(self):
        self.assertEqual(signature('@c_cstr(0) @c_outputs(-1,2,3)', 'string text, c_int base',
                                   '(c_int,int64,int64)'),
                         'int (*)(const char*, int, int64_t*, int64_t*)')

    def test_key_view_is_not_a_c_string(self):
        inputs = '_Iter? fields, bytes data, int64 offset, int64 length'
        self.assertEqual(signature('@c_bytes_view(1)', inputs, 'c_int'),
                         'int (*)(bson_iter_t*, xbytesview, int64_t, int64_t)')
        with self.assertRaises(ValueError):
            signature('@c_bytes_view(0)', inputs, 'c_int')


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


class VectorCallsTest(unittest.TestCase):
    graph = """Initial Symbol table:
xl_bson_read/20 (xl_bson_read)
  Calls: bson_unused/5
Optimized Symbol table:
xl_bson_read/20 (xl_bson_read)
  Calls: dispatch/30 bson_remote/4 bson_public/6
  References: bson_unused/5
dispatch/30 (dispatch)
  Calls: bson_view/1 bson_missing/3
bson_view/1 (bson_view)
  Calls: bson_nested/2 dispatch/30
unregistered/8 (unregistered)
  Calls: bson_unused/5
Final Symbol table:
xl_bson_read/20 (xl_bson_read)
  Calls: bson_unused/5
"""
    symbols = """00000001 T xl_bson_read
00000002 t dispatch
00000003 t bson_view
00000004 t bson_nested
00000006 t bson_unused
         U bson_remote
00000007 T bson_public
00000008 T unregistered
"""

    def test_only_calls_to_emitted_local_functions(self):
        targets = {'bson_' + key for key in ('view', 'nested', 'unused', 'remote', 'public', 'missing')}
        path = ['xl_bson_read', 'dispatch', 'bson_view']
        self.assertEqual(vector_inline_paths(self.graph, self.symbols, {'xl_bson_read'}, targets),
                         {'bson_view': path, 'bson_nested': path + ['bson_nested']})

    def test_no_unchecked_roots(self):
        self.assertEqual(vector_inline_paths(self.graph, self.symbols, {'other'}, {'bson_view'}), {})

    def test_missing_graph(self):
        with self.assertRaises(ValueError):
            vector_inline_paths('Final Symbol table:', self.symbols, set(), set())


if __name__ == '__main__':
    unittest.main()
