"""Checks for the independent Vault reader, using no service or credentials."""
import http.client
import io
import unittest
from unittest.mock import patch

from check_vault_extlib import reference_api


class Response(io.BytesIO):
    status = 200


class ReaderTests(unittest.TestCase):
    @patch("check_vault_extlib.http.client.HTTPSConnection")
    def test_stale_connection_reopens_for_reads(self, connect):
        conn = connect.return_value
        conn.getresponse.side_effect = [
            http.client.RemoteDisconnected(), Response(b'{"data":{"version":2}}'), Response(b'{"data":{}}')]
        with reference_api(8200, None, "fixture") as read:
            self.assertEqual(read("secret/data/a"), {"version": 2})
            self.assertEqual(read("secret/data/b"), {})
        self.assertEqual([c.args[:2] for c in conn.request.call_args_list], [
            ("GET", "/v1/secret/data/a"), ("GET", "/v1/secret/data/a"), ("GET", "/v1/secret/data/b")])
        self.assertEqual(conn.close.call_count, 2)

    @patch("check_vault_extlib.http.client.HTTPSConnection")
    def test_no_replay_after_lost_write(self, connect):
        conn = connect.return_value
        conn.getresponse.side_effect = TimeoutError()
        with reference_api(8200, None, "fixture") as write, self.assertRaises(TimeoutError):
            write("secret/data/a", {"data": {"color": "blue"}})
        self.assertEqual(conn.request.call_count, 1)
        self.assertEqual(conn.request.call_args.args[0], "POST")

    @patch("check_vault_extlib.http.client.HTTPSConnection")
    def test_reader_retry_is_bounded(self, connect):
        conn = connect.return_value
        conn.getresponse.side_effect = TimeoutError()
        with reference_api(8200, None, "fixture") as read, self.assertRaises(TimeoutError):
            read("secret/data/a")
        self.assertEqual(conn.request.call_count, 2)

    @patch("check_vault_extlib.http.client.HTTPSConnection")
    def test_no_retry_or_error_body_disclosure_on_http_failure(self, connect):
        conn = connect.return_value
        response = Response(b'{"errors":["private diagnostic"]}')
        response.status = 403
        conn.getresponse.return_value = response
        with reference_api(8200, None, "fixture") as read, self.assertRaises(ValueError) as error:
            read("secret/data/a")
        self.assertIn("403", str(error.exception))
        self.assertNotIn("private", str(error.exception))
        self.assertEqual(conn.request.call_count, 1)


if __name__ == "__main__":
    unittest.main()
