"""Validate staged host requirements before running any migrated program."""

import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xrt_upgrade import check_host, digest


class HostRequirementsTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.sdk = Path(temp.name)
        self.lib = self.sdk / ("xl.dll" if os.name == "nt" else "libxl.so")
        self.lib.write_bytes(b"runtime")
        self.header = self.sdk / "include/xrt.h"
        self.header.parent.mkdir()
        self.header.write_bytes(b"sdk")
        self.platform = "win_x64" if os.name == "nt" else "linux_x64"
        self.packages = self.sdk / "extlibs"
        self.main = self.packages / "api/xlang.package.json"
        self.variant = self.packages / "api/native/static/xlang.package.json"
        self.variant.parent.mkdir(parents=True)
        self.primary = dict(name="api", artifact={"runtimeSymbols": ["common", "dynamic"]},
                            native=dict(platform=self.platform, linkage="dynamic",
                                        variants={"static": "native/static/xlang.package.json"}))
        self.alternate = dict(name="api", artifact={"runtimeSymbols": ["common", "static"]},
                              native=dict(platform=self.platform, linkage="static"))
        self.sdks = {"api": dict(platform=self.platform, sdkXrtHeaderSha256=digest(self.header))}
        exports = patch("check_xrt_upgrade.exports_from_binary", return_value=["common", "dynamic", "static"])
        self.exports = exports.start()
        self.addCleanup(exports.stop)

    def check(self):
        self.main.write_text(json.dumps(self.primary), encoding="utf8")
        self.variant.write_text(json.dumps(self.alternate), encoding="utf8")
        return check_host(self.sdk, self.packages, {"api"}, self.sdks)

    def test_both_linkages_and_deduplicated_names(self):
        result = self.check()
        self.assertEqual(result["librarySha256"], digest(self.lib))
        self.assertEqual(result["nativePackages"], 1)
        self.assertEqual(result["runtimeSymbols"], {"common": ["api"], "dynamic": ["api"], "static": ["api"]})

    def test_source_package_still_checks_runtime(self):
        del self.primary["native"]
        self.sdks.clear()
        self.assertEqual(self.check()["nativePackages"], 0)
        self.exports.return_value = ["dynamic"]
        with self.assertRaisesRegex(ValueError, r"common \(api\)"):
            self.check()

    def test_reports_missing_symbols_and_header_mismatch_together(self):
        self.exports.return_value = ["common"]
        self.header.write_bytes(b"different")
        with self.assertRaisesRegex(ValueError, r"dynamic \(api\), static \(api\).*restage api"):
            self.check()

    def test_restage_if_the_provider_identity_is_unavailable(self):
        self.sdks.clear()
        with self.assertRaisesRegex(ValueError, "restage api"):
            self.check()

    def test_reject_mismatched_variant(self):
        self.alternate["name"] = "other"
        with self.assertRaisesRegex(ValueError, "unexpected variant"):
            self.check()
        self.alternate["name"] = "api"
        self.alternate["native"]["platform"] = "other"
        with self.assertRaisesRegex(ValueError, "restage api"):
            self.check()

    def test_reject_missing_or_redirected_variant(self):
        self.primary["native"]["variants"]["static"] = "../other/xlang.package.json"
        with self.assertRaisesRegex(ValueError, "invalid package path"):
            self.check()
        self.primary["native"]["variants"]["static"] = "xlang.package.json"
        with self.assertRaisesRegex(ValueError, "linkage"):
            self.check()

    def test_reject_invalid_symbol_lists(self):
        for value in ("name", [None], [""]):
            with self.subTest(value=value), self.assertRaisesRegex(ValueError, "invalid runtimeSymbols"):
                self.alternate["artifact"]["runtimeSymbols"] = value
                self.check()

    def test_detects_sdk_change_while_reading_exports(self):
        def change_sdk(*_):
            self.lib.write_bytes(b"other runtime")
            return ["common", "dynamic", "static"]

        self.exports.side_effect = change_sdk
        with self.assertRaisesRegex(ValueError, "SDK changed"):
            self.check()

    def test_empty_export_listing_is_not_a_match(self):
        self.exports.return_value = []
        with self.assertRaisesRegex(ValueError, "cannot read runtime exports"):
            self.check()
