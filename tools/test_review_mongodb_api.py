import unittest

if __package__:
    from . import review_mongodb_api as review
else:
    import review_mongodb_api as review


def fixture():
    catalog = {'declarations': [
        {'kind': 'FunctionDecl', 'header': 'mongoc-cursor.h', 'name': name} for name in (
            'mongoc_cursor_get_server_id', 'mongoc_cursor_get_hint', 'helper', 'future_call')
    ]}
    api = {
        'direct': ['mongoc_cursor_get_server_id'], 'bridge': ['xl_adapter'],
        'catalogEvidence': {'names': 4, 'directOnly': ['mongoc_cursor_get_server_id'],
                            'directAndNative': [], 'nativeOnly': [],
                            'unresolved': ['helper', 'mongoc_cursor_get_hint', 'future_call']},
        'cursorLegacyAliases': {'mongoc_cursor_get_hint': 'mongoc_cursor_get_server_id'},
    }
    for step, remaining in review.STEPS:
        api[step] = {'paths': {}, remaining: ['future_call', 'mongoc_cursor_get_hint']}
    api['vectorInlineEvidence']['paths']['helper'] = ['xl_adapter', 'local', 'helper']
    return catalog, api


class ReviewTest(unittest.TestCase):
    def test_disjoint_paths_and_unclassified(self):
        result = review.review(*fixture(), False)
        self.assertEqual(result['counts'], {'cursorAlias': 1, 'unclassified': 1})
        self.assertEqual(result['reviewGroups']['unclassified'], ['future_call'])
        self.assertEqual(result['directOrNative'] + result['inlinePaths'] + result['reviewNames'], 4)

    def test_reader_helpers_require_new_edges_and_imports(self):
        catalog, api = fixture()
        api['bridge'].append('xl_bson_reader_file_status')
        with self.assertRaises(ValueError):
            review.review(catalog, api, False)
        helpers = ['bson_error_clear', 'bson_error_reset']
        imports = ['bson_set_error', 'bson_strerror_r']
        for name in helpers + imports:
            catalog['declarations'].append({'kind': 'FunctionDecl', 'header': 'error.h', 'name': name})
        api['catalogEvidence']['names'] += 4
        api['catalogEvidence']['nativeOnly'] += imports
        api['catalogEvidence']['unresolved'] += helpers
        for step, remaining in review.STEPS:
            api[step][remaining] = sorted(api[step][remaining] + helpers)
        api['readerErrorEvidence'] = {
            'paths': {key: ['xl_bson_reader_file_status', key] for key in helpers},
            'imports': imports, 'unresolvedAfterReaderErrors': ['future_call', 'mongoc_cursor_get_hint']}
        result = review.review(catalog, api, False)
        self.assertEqual((result['directOrNative'], result['inlinePaths'], result['reviewNames']), (3, 3, 2))
        api['readerErrorEvidence']['imports'] = []
        with self.assertRaises(ValueError):
            review.review(catalog, api, False)

    def test_reject_inconsistent_evidence(self):
        for field in ('duplicate', 'direct', 'unknown', 'wrongTarget', 'wrongRoot', 'overlap', 'remainder', 'alias'):
            with self.subTest(field=field):
                catalog, api = fixture()
                paths = api['vectorInlineEvidence']['paths']
                if field == 'duplicate':
                    api['catalogEvidence']['nativeOnly'].append('helper')
                elif field == 'direct':
                    api['direct'].clear()
                elif field == 'unknown':
                    catalog['declarations'][-1]['name'] = 'another'
                elif field == 'wrongTarget':
                    paths['helper'][-1] = 'another'
                elif field == 'wrongRoot':
                    paths['helper'][0] = 'unknown'
                elif field == 'overlap':
                    api['numericInlineEvidence']['paths'].update(paths)
                elif field == 'remainder':
                    api['bconExtraction']['unresolvedAfterExtraction'].pop()
                elif field == 'alias':
                    api['cursorLegacyAliases']['mongoc_cursor_get_hint'] = 'mongoc_cursor_set_server_id'
                with self.assertRaises(ValueError):
                    review.review(catalog, api, False)

    def test_checked_and_related_operations_need_evidence(self):
        for key, header, target, kind in (
            ('bson_iter_utf8_len_unsafe', 'bson-iter.h', 'bson_iter_utf8', 'checkedVariant'),
            ('bson_oid_equal_unsafe', 'bson-oid.h', 'bson_oid_equal', 'checkedVariant'),
            ('mongoc_client_new', 'mongoc-client.h', 'mongoc_client_new_from_uri_with_error', 'relatedOperation'),
        ):
            self.assertEqual(review.group(key, header, {target}, {}, False), (kind, target))
            self.assertEqual(review.group(key, header, set(), {}, False), ('unclassified', None))

    def test_feature_setting_does_not_remove_names(self):
        for flag, group in ((False, 'sdkOptionOff'), (True, 'clientSideEncryption')):
            result = review.group('mongoc_client_enable_auto_encryption', 'mongoc-client.h', set(), {}, flag)
            self.assertEqual(result, (group, None))


if __name__ == '__main__':
    unittest.main()
