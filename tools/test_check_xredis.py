"""Guard the Redis codec surface independently of execution or a release tree."""

import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xredis as redis
from inventory_xrt_extlibs import inventory


class RedisMappingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        body = (redis.PACKAGE / "vendor/xredis.h").read_text(encoding="utf8")
        cls.table = inventory(body.split("#if defined(XREDIS_IMPLEMENTATION) && !defined(XREDIS_IMPLEMENTATION_ONCE)")[0])

    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.package = Path(folder.name) / "xredis"
        shutil.copytree(redis.PACKAGE, self.package)
        self.manifest = json.loads((self.package / "xlang.package.json").read_bytes())

    def audit(self):
        with patch.object(redis, "PACKAGE", self.package):
            return redis.language_mapping(self.table, self.manifest)

    def reject(self, file, before, after):
        path = self.package / file
        text = path.read_text(encoding="utf8")
        self.assertIn(before, text)
        path.write_text(text.replace(before, after, 1), encoding="utf8")
        with self.assertRaises(ValueError):
            self.audit()

    def test_upstream_subset(self):
        mapping, constants, records = self.audit()
        self.assertEqual(len(mapping), 21)
        self.assertEqual(len(constants), 55)
        self.assertEqual(sum(map(len, records.values())), 55)
        self.assertEqual(mapping["xredisReaderCreate"], "Reader.open")
        self.assertEqual(mapping["xredisReplyRelease"], "Reply.release")

    def test_native_reader_missing(self):
        self.manifest["artifact"]["cSources"].remove("native/reader.c")
        with self.assertRaises(ValueError):
            self.audit()

    def test_float_dependency_missing(self):
        self.manifest["artifact"]["xrtModules"].remove("XRT_MODULE_NUMBER_FLOAT")
        with self.assertRaises(ValueError):
            self.audit()

    def test_reply_call(self):
        self.reject("include/xlang_xredis_reply.h", "xredisReplyReaderFeed(", "xredisReaderFeed(")

    def test_reply_metadata(self):
        self.reject("include/xlang_xredis_reply.h", "node.Next, node.Attributes", "node.Attributes, node.Next")

    def test_size_field(self):
        self.reject("src/reply.xl", "c_size PartialNodes", "c_size Nodes")

    def test_event_escape(self):
        self.reject("src/reader.xl", '@lifetime("callback")', '@lifetime("owned")')

    def test_callback_trace(self):
        self.reject("native/reader.c", ".TraceRaw = traceReader", ".TraceRaw = NULL")

    def test_callback_drop(self):
        self.reject("native/reader.c", "reader->Owner.Drop(", "reader->Owner.Hold(")

    def test_close_during_feed(self):
        self.reject("native/reader.c", ".RequestClose = idle", ".RequestClose = NULL")

    def test_status_omitted(self):
        self.reject("src/reply.xl", "XREDIS_REPLY_YIELD", "XREDIS_REPLY_MORE")

    def test_borrowed_bytes(self):
        self.reject("src/reply.xl", '@c_output_view(3,"bytes")', "")


if __name__ == "__main__":
    unittest.main()
