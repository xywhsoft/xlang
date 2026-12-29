"""Exercise the offline Connector/C inventory without loading a database client."""

import unittest

from check_mysql_api import (PLUGIN_KINDS, compare_exports, dynamic_exports, exported_names,
                             plugin_constants, replication_exports)


class ClientPluginConstants(unittest.TestCase):
    def test_header_definitions(self):
        numbers = {name: str(i) for i, name in enumerate(sorted(PLUGIN_KINDS))}
        header = ''.join(f'#define {name}  {n} /* client */\n' for name, n in numbers.items())
        self.assertEqual(plugin_constants(header, numbers), {k: int(v) for k, v in numbers.items()})
        for name in PLUGIN_KINDS:
            with self.assertRaisesRegex(ValueError, name):
                plugin_constants(header, {**numbers, name: '99'})
            with self.assertRaisesRegex(ValueError, name):
                plugin_constants(header + f'#define {name} {numbers[name]}\n', numbers)
            with self.assertRaisesRegex(ValueError, name):
                plugin_constants(header.replace(name, name + '_INTERFACE_VERSION'), numbers)


class RuntimeSymbols(unittest.TestCase):
    def test_pe_name_table_and_imports(self):
        data = """maria.dll: file format pei-x86-64
 [ 9] mysql_not_an_export
[Ordinal/Name Pointer] Table -- Ordinal Base 1
        Ordinal Hint Name
 [ 65] +base[ 66] 0041 mysql_eof
 [ 66] mysql_init

 [ 11] after_the_table
"""
        self.assertEqual(exported_names(data, True), {'mysql_eof', 'mysql_init'})

    def test_elf_ignores_imports_and_nondefault_versions(self):
        data = """libmariadb.so.3: file format elf64-x86-64
0000      DF *UND* 0000 (GLIBC_2.2) undefined
1234 g    DF .text 0000 (OLD) only_old
2345 g    DF .text 0012 (OLD) mysql_eof
2345 g    DF .text 0012 CURRENT mysql_eof
3456 w    DF .text 0010 Base weak_export
4567 g    DO .data 0004 CURRENT library_data
"""
        self.assertEqual(exported_names(data, False), {'mysql_eof', 'weak_export', 'library_data'})

    def test_replication_includes_connected_client_and_event_lifetime(self):
        used = {'mariadb_rpl_' + name for name in
                ('init_ex', 'close', 'errno', 'error', 'optionsv', 'get_optionsv', 'open', 'fetch')}
        used.add('mariadb_free_rpl_event')
        used.add('mariadb_rpl_extract_rows')
        report = replication_exports(used | {'mysql_init'})
        self.assertEqual(report, {'referenced': sorted(used), 'unmapped': []})
        for function in used:
            with self.assertRaisesRegex(ValueError, function):
                replication_exports(used - {function})

    def test_dynamic_columns_are_separate_and_platform_specific(self):
        self.assertEqual(dynamic_exports({'mysql_init'}, False), {'supported': False, 'exports': []})
        with self.assertRaisesRegex(ValueError, 'mariadb_dyncol_check'):
            dynamic_exports({'mysql_init'}, True)
        with self.assertRaisesRegex(ValueError, 'mariadb_dyncol_check'):
            dynamic_exports({'mariadb_dyncol_check'}, False)

    def test_dynamic_init_is_a_macro(self):
        with self.assertRaisesRegex(ValueError, 'mariadb_dyncol_check') as err:
            dynamic_exports(set(), True)
        self.assertNotIn('mariadb_dyncol_init', str(err.exception))

    def test_different_format_or_no_exports(self):
        for text in ('', 'file format elf32-i386', 'file format elf64-x86-64'):
            with self.assertRaises(ValueError):
                exported_names(text, False)
        with self.assertRaises(ValueError):
            exported_names('file format pei-x86-64', True)

    def test_overlap_between_direct_and_native_is_counted_once(self):
        report = dict(function_declarations=4, native_references=['both', 'bridge'],
                      direct_signatures_checked={'both': 'int'}, declarations_without_reference=['unused', 'absent'])
        data = compare_exports(report, {'both', 'bridge', 'unused', 'other'})
        self.assertEqual(data['referenced_and_exported'], ['both', 'bridge'])
        self.assertEqual(data['exported_without_reference'], ['unused'])
        self.assertEqual(data['declared_without_export'], ['absent'])
        self.assertEqual(data['other_named_exports'], ['other'])
        with self.assertRaisesRegex(ValueError, 'bridge'):
            compare_exports(report, {'both'})
        with self.assertRaisesRegex(ValueError, 'inconsistent'):
            compare_exports(dict(report, function_declarations=5), {'both', 'bridge'})


if __name__ == '__main__':
    unittest.main()
