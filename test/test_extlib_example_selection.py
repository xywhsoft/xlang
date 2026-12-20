"""Selection must never promote a service example to the offline suite."""
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import check_extlib_examples as runner


class ExampleSelection(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.cli = self.root / 'xl'
        self.cli.write_bytes(b'fixture')
        for package, names in [('pdf', ('stock_heatmap', 'invoice')),
                               ('mysql', ('label_payload', 'query')),
                               ('rabbitmq', ('tls_preflight',))]:
            folder = self.root / package
            (folder / 'native').mkdir(parents=True)
            (folder / 'examples').mkdir()
            (folder / 'native/lib').write_bytes(b'library')
            for name in names:
                (folder / f'examples/{name}.xl').write_bytes(b'example')
            manifest = {'name': package, 'version': '1.0.0', 'artifact': {'xlSources': []}, 'coverage': {'tests': []}}
            (folder / 'xlang.package.json').write_text(json.dumps(manifest), encoding='utf-8')

    def cli_call(self, *opts):
        with patch.object(sys, 'argv', ['check_extlib_examples', '--package-root', str(self.root), *opts]):
            runner.main()

    def test_list_is_read_only(self):
        output = io.StringIO()
        with patch.object(runner.subprocess, 'run') as launch, contextlib.redirect_stdout(output):
            self.cli_call('--list', '--example', 'mysql/query', '--example', 'pdf/invoice')
        launch.assert_not_called()
        self.assertEqual(output.getvalue().splitlines(), ['mysql/query\tcheck-only', 'pdf/invoice\toffline'])

    def test_explicit_unavailable_examples_fail_before_execution(self):
        with patch.object(runner.subprocess, 'run') as launch:
            for denied in ['mysql/query', 'rabbitmq/tls_preflight']:
                with self.assertRaisesRegex(ValueError, 'Not in offline suite'):
                    runner.check(self.cli, self.root, 1, 1, True, {'pdf/invoice', denied})
        launch.assert_not_called()

    def test_names_are_not_paths_or_patterns(self):
        for name in ['mysql/query.xl', '../pdf', 'pdf/../invoice', 'pdf/*', 'pdf', 'nope/query', 'pdf/absent']:
            with self.subTest(name=name), self.assertRaises(ValueError):
                runner.inventory(self.root, {name})

    def test_static_service_check_and_scope(self):
        with patch.object(runner.subprocess, 'run') as launch:
            launch.return_value.returncode = 0
            result = runner.check(self.cli, self.root, 1, 1, selected={'mysql/query'})
        launch.assert_called_once()
        self.assertEqual(launch.call_args.args[0][1], 'check')
        self.assertEqual(result['passed'], ['mysql/examples/query.xl'])
        self.assertEqual(list(result['packages']), ['mysql'])
        self.assertEqual(result['offlineInputsSha256'], {})
        self.assertEqual(result['offline'], {})

    def test_subset_receipt_and_output(self):
        output = io.StringIO()
        receipt = self.root / 'subset.json'
        selected = 'mysql/label_payload'
        expected = runner.OFFLINE['mysql']['label_payload']
        with patch.object(runner.subprocess, 'run') as launch, contextlib.redirect_stdout(output):
            launch.return_value.returncode = 0
            launch.return_value.stdout = expected
            self.cli_call('--cli', str(self.cli), '--example', selected, '--example', selected,
                          '--run-offline', '--receipt', str(receipt))
        self.assertEqual(launch.call_count, 4)
        self.assertIn(expected, output.getvalue())
        result = json.loads(receipt.read_bytes())
        self.assertEqual(list(result['offline']), ['mysql/examples/label_payload.xl'])
        self.assertEqual(list(result['offlineInputsSha256']), ['mysql/native/lib'])
        self.assertEqual(result['packages']['mysql']['examples'], 1)
        self.assertNotIn('mysql/examples/query.xl', result['inputsSha256'])


if __name__ == '__main__':
    unittest.main()
