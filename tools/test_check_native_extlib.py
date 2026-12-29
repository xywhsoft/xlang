import unittest
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Event

from check_native_extlib import (
    apply_mysql_tls_profile, case_outputs, mysql_tls_profile, qualify_parallel, reporting_cases, storage_budget_result,
)


class NativeQualificationTests(unittest.TestCase):
    def test_progress_after_cleanup(self):
        output = StringIO()
        with TemporaryDirectory() as directory:
            work = Path(directory)

            def qualify(item):
                with case_outputs(work, 'sample.exe') as (exe, data):
                    exe.write_bytes(b'partial')
                    (data / 'private').write_bytes(b'fixture')
                    self.assertFalse(output.getvalue())
                    raise RuntimeError('diagnostic')

            report = reporting_cases(qualify, 1, output)
            with self.assertRaisesRegex(RuntimeError, 'diagnostic'):
                report(('test/sample.xl', 'expected output'))
            self.assertEqual(list(work.iterdir()), [])
            self.assertEqual(output.getvalue(), '[1/1] FAIL test/sample.xl\n')

    def test_parallel_progress_preserves_results_and_counts(self):
        output = StringIO()
        cases = {f'test/{i}.xl': i for i in range(12)}
        report = reporting_cases(lambda item: item, len(cases), output)
        self.assertEqual(qualify_parallel(report, cases, 3), list(cases.items()))
        lines = output.getvalue().splitlines()
        self.assertEqual([row.split(' PASS ')[0] for row in lines],
                         [f'[{i}/12]' for i in range(1, 13)])
        self.assertCountEqual([row.split(' PASS ')[1] for row in lines], cases.keys())

    def test_case_outputs_release_program_and_database_siblings(self):
        with TemporaryDirectory() as directory:
            work = Path(directory)
            library = work / 'library.dll'
            library.write_bytes(b'shared')
            for _ in range(2):
                with case_outputs(work, 'orders.exe') as (program, data):
                    self.assertEqual(program.parent, library.parent)
                    self.assertEqual(data.parent, work)
                    self.assertFalse(program.exists())
                    program.write_bytes(b'program')
                    (data / 'orders-db').mkdir()
                    (data / 'orders-db.backup').write_bytes(b'sibling')
                self.assertEqual(list(work.iterdir()), [library])

    def test_case_outputs_cleanup_on_failure_and_interrupt(self):
        with TemporaryDirectory() as directory:
            work = Path(directory)
            for error in (RuntimeError, KeyboardInterrupt):
                with self.assertRaises(error):
                    with case_outputs(work, 'orders') as (program, data):
                        program.write_bytes(b'partial')
                        (data / 'output.pdf').write_bytes(b'partial')
                        raise error()
                self.assertEqual(list(work.iterdir()), [])
            with case_outputs(work, 'unused'):
                pass
            self.assertEqual(list(work.iterdir()), [])

    def test_case_outputs_isolate_workers_and_protect_existing_files(self):
        with TemporaryDirectory() as directory:
            work = Path(directory)
            with case_outputs(work, 'first') as (first, first_data):
                first.write_bytes(b'first')
                for name in ('first', '../other'):
                    with self.assertRaises(FileExistsError):
                        with case_outputs(work, name):
                            self.fail('Reused an existing or unrelated path')
                with case_outputs(work, 'second') as (second, second_data):
                    self.assertNotEqual(first_data, second_data)
                    second.write_bytes(b'second')
                self.assertFalse(second.exists())
                self.assertFalse(second_data.exists())
                self.assertEqual(first.read_bytes(), b'first')
                self.assertTrue(first_data.is_dir())
            self.assertEqual(list(work.iterdir()), [])

    def test_live_storage_budget_accepts_complete_measurements(self):
        prefix = 'Database storage check '
        for remaining in (0, 9012, 67108864):
            self.assertEqual(storage_budget_result(prefix + f'within 64 MiB, {remaining} bytes free'), 'within')
        self.assertEqual(storage_budget_result(prefix + 'exceeded 64 MiB after 3 entries'), 'exceeded')

    def test_storage_budget_rejects_incomplete_or_out_of_range_values(self):
        for tail in ('', 'within 64 MiB, 67108865 bytes free', 'within 64 MiB, -1 bytes free',
                     'within 64 MiB, 2 bytes free\nunexpected', 'exceeded 64 MiB after 0 entries',
                     'exceeded 64 MiB after 9223372036854775808 entries', 'exceeded 64 MiB after 03 entries'):
            with self.subTest(tail=tail), self.assertRaises(RuntimeError):
                storage_budget_result('Database storage check ' + tail)

    def test_dedicated_mysql_tls_profile_is_case_local(self):
        fields = ('HOST', 'PORT', 'USER', 'PASSWORD')
        settings = {'XLANG_MYSQL_TLS_' + key: object() for key in fields}
        ordinary = {'XLANG_MYSQL_' + key: object() for key in fields}
        ordinary['XLANG_MYSQL_SOCKET'] = object()
        ordinary['XLANG_MYSQL_TLS_CA'] = object()
        environ = {**ordinary, **settings}
        profile = mysql_tls_profile(environ, True)
        self.assertEqual(environ, ordinary)
        jit, aot = environ.copy(), environ.copy()
        apply_mysql_tls_profile('test/tls_options.xl', profile, jit, aot)
        self.assertEqual(jit, ordinary)
        self.assertEqual(aot, ordinary)
        apply_mysql_tls_profile('test/tls_connection.xl', profile, jit, aot)
        for runtime in (jit, aot):
            self.assertNotIn('XLANG_MYSQL_SOCKET', runtime)
            self.assertIs(runtime['XLANG_MYSQL_TLS_CA'], ordinary['XLANG_MYSQL_TLS_CA'])
            for key in fields:
                self.assertIs(runtime['XLANG_MYSQL_' + key], settings['XLANG_MYSQL_TLS_' + key])
        self.assertEqual(environ, ordinary)
        example = ordinary.copy()
        apply_mysql_tls_profile('examples/dock_health.xl', profile, example)
        self.assertEqual(jit, example)

    def test_mysql_tls_profile_has_no_partial_fallback(self):
        with self.assertRaisesRegex(ValueError, 'all four'):
            mysql_tls_profile({'XLANG_MYSQL_TLS_HOST': object()}, True)
        settings = {'XLANG_MYSQL_TLS_PASSWORD': object()}
        self.assertFalse(mysql_tls_profile(settings, False))
        self.assertFalse(settings)
        self.assertFalse(mysql_tls_profile({}, True))
        ordinary = {'XLANG_MYSQL_SOCKET': object()}
        jit = ordinary.copy()
        apply_mysql_tls_profile('test/tls_connection.xl', {}, jit)
        self.assertEqual(ordinary, jit)

    def test_results_follow_suite_order(self):
        second = Event()

        def run(item):
            key, value = item
            if key == 'a':
                self.assertTrue(second.wait(5))
            if key == 'b':
                second.set()
            return key, value * 2

        self.assertEqual(qualify_parallel(run, {'a': 1, 'b': 2, 'c': 3}, 2),
                         [('a', 2), ('b', 4), ('c', 6)])

    def test_single_failure_keeps_exception(self):
        failure = ValueError('test fixture rejected')

        def run(item):
            if item[0] == 'a':
                raise failure

        with self.assertRaises(ValueError) as error:
            qualify_parallel(run, {'a': 1, 'b': 2}, 2)
        self.assertIs(error.exception, failure)

    def test_multiple_failures_include_case_names_and_first_cause(self):
        cases = {'test/second.xl': ValueError('first failure'),
                 'examples/success.xl': None,
                 'test/first.xl': RuntimeError('second failure')}

        def run(item):
            if item[1] is not None:
                raise item[1]

        with self.assertRaises(RuntimeError) as error:
            qualify_parallel(run, cases, 2)
        self.assertEqual(str(error.exception), '2 failed programs: test/second.xl, test/first.xl')
        self.assertIs(error.exception.__cause__, cases['test/second.xl'])


if __name__ == '__main__':
    unittest.main()
