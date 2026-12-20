"""Keep the transport and scoped callback ABI tied to the XOAUTH2 package."""

from pathlib import Path
import shutil
import tempfile
import unittest
from unittest.mock import patch

from inventory_xrt_extlibs import inventory
import stage_xoauth2_native as native


class TransportMappingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        header = (native.PACKAGE / "vendor/xoauth2.h").read_text(encoding="utf8")
        cls.table = inventory(header.split("#if defined(XOAUTH2_IMPLEMENTATION) && !defined(XOAUTH2_IMPLEMENTATION_ONCE)")[0])

    def test_public_transport(self):
        entries, helpers = native.api_mapping(self.table)
        self.assertEqual(len(entries), 27)
        self.assertEqual(sum(len(row["language"]) for row in entries.values()), 34)
        self.assertTrue(all(row["scope"] == "method" for row in entries.values()))
        self.assertEqual(entries["xoauth2HttpXrt"]["method"], "HttpTransport.request")
        self.assertIn("Client.useHttp", helpers)
        self.assertIn("HttpRequest.reply", helpers)

    def test_native_coverage(self):
        functions = self.table["functions"].copy()
        functions.pop("xoauth2HttpXrtCleanupPending")
        with self.assertRaisesRegex(ValueError, "incomplete XOAUTH2"):
            native.api_mapping({**self.table, "functions": functions})

    def reject(self, filename, old, new):
        with tempfile.TemporaryDirectory() as directory:
            base = Path(directory)
            for part in ("native", "src"):
                shutil.copytree(native.PACKAGE / part, base / part)
            path = base / filename
            source = path.read_text(encoding="utf8")
            self.assertEqual(source.count(old), 1)
            path.write_text(source.replace(old, new), encoding="utf8")
            with patch.object(native, "PACKAGE", base), self.assertRaises(ValueError):
                native.api_mapping(self.table)

    def test_public_slots(self):
        for old, new in (
            ('@c_outputs(1,2)', '@c_outputs(2,1)'),
            ('@c_output_bytes(2,3,', '@c_output_bytes(3,2,'),
            ('"authorization",3,"c_string"', '"authorization",2,"c_string"'),
            ('@factory(0,0,rollbackTransport)', '@factory(1,0,rollbackTransport)'),
            ('@c_null(2,"const char*") @c_result("bool_status") func open', '@c_null(1,"const char*") @c_result("bool_status") func open'),
        ):
            with self.subTest(old=old):
                self.reject("src/transport.xl", old, new)

    def test_transport_lifecycle(self):
        for old, new in (
            ('xrtNetEnginePin(engine)', 'true'),
            ('xrtNetEngineUnpin(self->borrowed)', 'true'),
            ('visit(xrtNetEngineOwnership(self->borrowed), context)', 'true'),
            ('self->cleanupOnly = !self->active', 'self->cleanupOnly = false'),
            ('xoauth2HttpXrtCleanup(self->http)', 'true'),
            ('xoauth2HttpXrtDestroy(self->http)', '(void)0'),
            ('request->body, request->authorization', 'request->authorization, request->body'),
            ('xoauth2HttpXrtCleanupPending(timeoutMs, pending)', 'true'),
        ):
            with self.subTest(old=old):
                self.reject("native/transport.c", old, new)

    def test_callback_lifetime(self):
        for old, new in (
            ('@lifetime("callback")', '@lifetime("caller")'),
            ('@scope("XL6Xoauth2ClientScope")', ''),
            ('get authorization() as string?', 'get authorization() as string'),
            ('@c_owned_callback(0,-1,', '@c_owned_callback(0,0,'),
            ('@c_text_view(1)', '@c_text_view(0)'),
        ):
            with self.subTest(old=old):
                self.reject("src/client.xl", old, new)

    def test_callback_ownership(self):
        for old, new in (
            ('callback->Hold(callback->reference.Data)', 'true'),
            ('saved.Drop(saved.reference.Data)', 'true'),
            ('owner->inCallback = true', 'owner->inCallback = false'),
            ('visit(owner->callback.reference, context)', 'true'),
            ('XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY', '0'),
            ('xrtSetErrorTake(result.error)', 'xrtErrorFree(result.error)'),
            ('xrtFree(request.response)', '(void)0'),
            ('memchr(body.Data, 0, body.Size)', 'false'),
        ):
            with self.subTest(old=old):
                self.reject("native/client.c", old, new)


if __name__ == "__main__":
    unittest.main()
