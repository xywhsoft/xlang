"""Regression checks for the RabbitMQ public entry point inventory."""
from pathlib import Path
import unittest
from unittest.mock import patch

if __package__:
    from . import check_rabbitmq_api as api
else:
    import check_rabbitmq_api as api


ROOT = Path(__file__).resolve().parents[1] / 'lib/bindings/rabbitmq'


class BindingRoutesTest(unittest.TestCase):
    def setUp(self):
        self.sources = [path.read_text(encoding='utf-8') for path in sorted((ROOT / 'src').glob('*.xl'))]
        self.tests = {f'test/{path.name}': path.read_text(encoding='utf-8') for path in (ROOT / 'test').glob('*.xl')}
        names = {n if n.endswith('_amqp_pool') else 'amqp_' + n
                 for _, _, group in api.ROUTES for n in group.split()}
        self.functions = dict.fromkeys(names)
        self.imported = names - api.ADAPTERS.keys()

    def routes(self):
        return api.binding_routes(self.functions, self.imported, self.sources, self.tests)

    def test_inventory(self):
        routes = self.routes()
        self.assertEqual(len(routes), 114)
        adapters = {name for name, row in routes.items() if row['linkage'] == 'adapter'}
        self.assertEqual(adapters, {'amqp_error_string', 'amqp_set_sockfd', 'amqp_ssl_socket_set_key_buffer',
                                    'amqp_ssl_socket_set_verify'})
        self.assertEqual(routes['amqp_consume_message']['entry'], 'ProtocolConnection.readEnvelope')
        self.assertEqual(routes['amqp_data_in_buffer']['entry'], 'Consumer.poll')

    def test_lost_import_or_unmapped_sdk_function(self):
        self.imported.remove('amqp_basic_nack')
        with self.assertRaisesRegex(ValueError, 'amqp_basic_nack'):
            self.routes()
        self.imported.add('amqp_basic_nack')
        self.imported.add('amqp_unmapped')
        self.functions['amqp_unmapped'] = None
        with self.assertRaisesRegex(ValueError, 'amqp_unmapped'):
            self.routes()

    def test_wrong_owner_or_visibility(self):
        self.sources = [s.replace('static func fromTcp(', 'private static func fromTcp(') for s in self.sources]
        self.sources.append('export class Unrelated\n    static func fromTcp(int fd)\n    end\nend\n')
        with self.assertRaisesRegex(ValueError, 'ProtocolConnection.fromTcp'):
            self.routes()

    def test_reference_only_in_comments_and_strings(self):
        self.tests['test/status.xl'] = '// rabbitmq.errorString(1)\nprintln("rabbitmq.errorString(1)")'
        with self.assertRaisesRegex(ValueError, 'errorString'):
            self.routes()

    def test_duplicate_route(self):
        with patch.object(api, 'ROUTES', api.ROUTES + (api.ROUTES[0],)):
            with self.assertRaisesRegex(ValueError, 'Duplicate'):
                self.routes()


if __name__ == '__main__':
    unittest.main()
