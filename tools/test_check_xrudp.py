"""Guard the Rudp binding surface independently of execution or a release tree."""

import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import stage_xrt_source_package as staging
import check_xrudp as rudp
from inventory_xrt_extlibs import inventory


class RudpMappingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        body = (rudp.PACKAGE / "vendor/xrudp.h").read_text(encoding="utf8")
        cls.table = inventory(body.split("#if defined(XRUDP_IMPLEMENTATION) && !defined(XRUDP_IMPLEMENTATION_ONCE)")[0])

    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.package = Path(folder.name) / "xrudp"
        shutil.copytree(rudp.PACKAGE, self.package)
        self.manifest = json.loads((self.package / "xlang.package.json").read_bytes())

    def audit(self):
        with patch.object(rudp, "PACKAGE", self.package):
            return rudp.language_mapping(self.table, self.manifest)

    def reject(self, file, before, after):
        path = self.package / file
        text = path.read_text(encoding="utf8")
        self.assertIn(before, text)
        path.write_text(text.replace(before, after, 1), encoding="utf8")
        with self.assertRaises(ValueError):
            self.audit()

    def test_profile(self):
        mapping, constants, fields = self.audit()
        self.assertEqual(len(mapping), 25)
        self.assertEqual(len(constants), 58)
        self.assertEqual(sum(map(len, fields.values())), 62)
        self.assertEqual(mapping["xrtRudpDatagramSent"], "Datagrams.sent")

    def test_broader_sources_need_review(self):
        self.manifest["artifact"]["cSources"].append("native/second.c")
        with self.assertRaises(ValueError):
            self.audit()

    def test_both_license_sources_survive_staging(self):
        # Use a real binding root for staging, separate from the target.
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            shutil.copytree(self.package, root / "lib/bindings/xrudp")
            with patch.object(staging, "ROOT", root):
                staged = staging.stage("xrudp", root / "extlibs")
                notices = json.loads((staged / "upstream.json").read_bytes())["licenses"]
                self.assertEqual({entry["path"] for entry in notices}, {"LICENSE", "extlibs/xrudp/LICENSE"})
                self.assertEqual({entry["sha256"] for entry in notices}, {staging.sha256(staged / "vendor/LICENSE")})

    def test_conflicting_licenses(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            shutil.copytree(self.package, root / "lib/bindings/xrudp")
            lock = json.loads(staging.BASELINE.read_bytes())
            lock["products"]["xrudp"]["licenses"][0]["sha256"] = "0" * 64
            baseline = root / "upstream.json"
            baseline.write_text(json.dumps(lock), encoding="utf8")
            with patch.object(staging, "ROOT", root), patch.object(staging, "BASELINE", baseline):
                with self.assertRaisesRegex(ValueError, "pinned XRT license"):
                    staging.stage("xrudp", root / "extlibs")
            self.assertFalse((root / "extlibs/xrudp").exists())


# Exercise every class, record projection, lifetime and physical argument check.
MUTATIONS = {
    "result_type": ("src/wire.xl", "c_int XRUDP_OK"),
    "missing_constant": ("src/wire.xl", "export const c_uint XRUDP_FRAMES_MAX = 64"),
    "high_word": ("src/wire.xl", "uint64 ConnectionHigh"),
    "payload_size": ("src/wire.xl", "c_ushort PayloadSize"),
    "payload_offset": ("src/wire.xl", "c_size PayloadOffset"),
    "flags": ("src/wire.xl", "c_uchar Flags"),
    "next": ("src/wire.xl", "c_size Next"),
    "packet": ("src/wire.xl", "xl6RudpPacketDecode"),
    "packet_overload": ("src/wire.xl", "func packetEncode(Buffer output, WireHeader header, Buffer payload)"),
    "frame_input": ("src/wire.xl", "func frameNext(bytes input"),
    "frame_append": ("src/wire.xl", "func frameAppend(Buffer output"),
    "in_place": ("src/wire.xl", "func packetEncodeInPlace"),
    "frame_in_place": ("src/wire.xl", "func frameAppendInPlace"),
    "slice": ("src/wire.xl", "@c_output_view(3,\"bytes\")"),
    "replay_init": ("src/wire.xl", "@c_inplace(\"xrudpreplay\")"),
    "replay_check": ("src/wire.xl", "xrtRudpReplayCheck"),
    "replay_accept": ("src/wire.xl", "xrtRudpReplayAccept"),
    "replay_bits": ("src/wire.xl", "func word("),
    "largest": ("src/wire.xl", "func largest("),
    "channel_type": ("src/datagram.xl", "c_uchar Priority"),
    "replace": ("src/datagram.xl", "bool ReplacePending"),
    "weight": ("src/datagram.xl", "c_ushort Weight"),
    "sequence": ("src/datagram.xl", "uint64 Sequence"),
    "deadline": ("src/datagram.xl", "uint64 DeadlineUs"),
    "state": ("src/datagram.xl", "uint64 DroppedMode"),
    "channel_state": ("src/datagram.xl", "uint64 ReceiveSequence"),
    "queue_config": ("src/datagram.xl", "c_uint PayloadCapacity"),
    "initializer": ("src/datagram.xl", "xrtRudpDatagramConfigInit"),
    "rollback": ("src/datagram.xl", "@factory(1,0,_destroyDatagrams)"),
    "drop": ("src/datagram.xl", "@c_result(\"local_drop\")"),
    "pool_abort": ("src/datagram.xl", "xrtRudpDatagramAbort"),
    "configure": ("src/datagram.xl", "xrtRudpDatagramConfigure"),
    "read": ("src/datagram.xl", "func read(Buffer? output"),
    "peek": ("src/datagram.xl", "@c_output_view(3,\"bytes\")"),
    "peek_info": ("src/datagram.xl", "func peekSendInfo("),
    "input": ("src/datagram.xl", "func input(c_uint id, bool sequenced, uint64 sequence, Buffer data"),
    "sent": ("src/datagram.xl", "xrtRudpDatagramSent"),
    "clock": ("src/datagram.xl", "xrtRudpDatagramMaintain"),
    "header": ("native/wire.c", "readWord(h->ConnectionId + 8)"),
    "encode": ("native/wire.c", "writeWord(h.ConnectionId, header->ConnectionHigh)"),
    "packet_range": ("native/wire.c", "packet.Payload - (const unsigned char*)input"),
    "frame_range": ("native/wire.c", "frame.Data - (const unsigned char*)input"),
    "cursor": ("native/wire.c", "output->Next = offset"),
    "bounds": ("native/wire.c", "size > input.Size - offset"),
    "word_bounds": ("native/wire.c", "index >= XRUDP_REPLAY_WORDS"),
    "owner": ("native/wire.c", "DestroyUnadopted = dropReplay"),
    "decoder": ("native/wire.c", "input, size, &packet"),
    "encoder": ("native/wire.c", "written, &h, payload, size"),
    "iterator": ("native/wire.c", "&offset, &frame"),
    "precondition": ("include/xlang_xrudp_wire.h", "offset > capacity || header->PayloadSize"),
    "overlap": ("include/xlang_xrudp_wire.h", "start > capacity || size"),
    "append": ("include/xlang_xrudp_wire.h", "capacity - offset, written"),
    "frames": ("include/xlang_xrudp_wire.h", "input, size, count"),
    "reset": ("include/xlang_xrudp_wire.h", "#define xl6RudpReplayReset xrtRudpReplayInit"),
    "metadata": ("include/xlang_xrudp_datagram.h", "*info = view.Info"),
    "snapshot": ("include/xlang_xrudp_datagram.h", "{view.Data, view.Info.Size}"),
    "write": ("include/xlang_xrudp_datagram.h", "now, deadline, &value"),
    "copy_seen": ("include/xlang_xrudp_datagram.h", "if (result == XRUDP_OK) *sequence"),
    "trim": ("include/xlang_xrudp_datagram.h", "pool, maximum, count"),
    "read_size": ("include/xlang_xrudp_datagram.h", "capacity, now, info"),
    "select": ("include/xlang_xrudp_datagram.h", "xrtRudpDatagramPeekSend(pool, &view)"),
    "pool_destroy": ("native/datagram.c", "xrtRudpDatagramDestroy(raw)"),
    "pool_finalizer": ("native/datagram.c", ".Destroy = dropDatagrams"),
}


def mutation_test(file, before):
    def test(self):
        self.reject(file, before, "missing_binding")

    return test


for name, replacements in MUTATIONS.items():
    setattr(RudpMappingTests, "test_" + name, mutation_test(*replacements))


if __name__ == "__main__":
    unittest.main()
