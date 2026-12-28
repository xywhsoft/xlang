"""Validate staged host requirements before running any migrated program."""

import json
import os
import re
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xrt_upgrade import acme_runtime_symbols, check_host, digest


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

    def test_acme_declarations_match_the_resident_registry(self):
        root = Path(__file__).resolve().parents[1]
        source = root / "lib/bindings/xacme"
        package = json.loads((source / "xlang.package.json").read_bytes())
        registry = (root / "src/runtime/xl6_xacme_symbols.inc").read_text(encoding="utf8")
        resident = set(re.findall(r"(?m)^XL6_TEXT_EXPORT\((\w+),\s*XACME\)", registry))
        self.assertTrue(resident)
        self.assertEqual(acme_runtime_symbols(source, package["artifact"]),
                         resident | {"xl6ForeignDataSnapshotV1", "xrtFree"})

    def test_acme_needs_the_symbols_of_the_installed_binding(self):
        base = self.packages / "xacme"
        base.mkdir()
        main = base / "xlang.package.json"
        artifact = dict(kind="source", xlSources=["provider.xl", "store.xl"], runtimeSymbols=["common"])
        main.write_text(json.dumps(dict(name="xacme", artifact=artifact)), encoding="utf8")
        provider = base / "provider.xl"
        old = ('// extern "ignored" func Removed()\n'
               'extern "IgnoredType" class Holder\n'
               '    private extern "make" create()\n'
               '    extern "drop" @no_raise destroy()\n'
               '    extern "readId" get Id() as string\n'
               'end\n')
        provider.write_text(old, encoding="utf-8-sig")
        (base / "store.xl").write_text('static extern "store" @owned func Load() as string\n', encoding="utf8")
        self.exports.return_value = ["common", "make", "drop", "readId", "store"]
        host = check_host(self.sdk, self.packages, {"xacme"}, {})
        self.assertEqual(host["runtimeSymbols"], {key: ["xacme"] for key in self.exports.return_value})
        lookup = "xl6AcmeProviderIndexV1"
        provider.write_text(old + f'extern "{lookup}" func Find(string name) as int\n', encoding="utf8")
        with self.assertRaisesRegex(ValueError, r"missing runtime exports xl6AcmeProviderIndexV1 \(xacme\)"):
            check_host(self.sdk, self.packages, {"xacme"}, {})
        self.exports.return_value.append(lookup)
        host = check_host(self.sdk, self.packages, {"xacme"}, {})
        self.assertEqual(host["runtimeSymbols"][lookup], ["xacme"])

    def test_inline_adapter_needs_the_host_lookup_and_its_header(self):
        base = self.packages / "xacme"
        (base / "include").mkdir(parents=True)
        artifact = dict(xlSources=["provider.xl"], includeDirs=["include"])
        (base / "provider.xl").write_text(
            '    static extern "xlAcmeProviderIndex" @header("xacme_provider.h") '
            '@no_raise @c_text_view(0) func IndexOf(string name) as int\n', encoding="utf8")
        header = base / "include/xacme_provider.h"
        header.write_text("extern int64_t xl6AcmeProviderIndexV1(xstrview);\n", encoding="utf8")
        self.assertEqual(acme_runtime_symbols(base, artifact), {"xl6AcmeProviderIndexV1"})
        with self.assertRaisesRegex(ValueError, "include directory"):
            acme_runtime_symbols(base, dict(artifact, includeDirs=[]))
        header.write_text("extern int64_t xl6AcmeProviderIndexV1(char*);\n", encoding="utf8")
        with self.assertRaisesRegex(ValueError, "lookup declaration"):
            acme_runtime_symbols(base, artifact)

    def test_acme_requires_readable_binding_declarations(self):
        base = self.packages / "xacme"
        base.mkdir()
        (base / "empty.xl").write_text("// no imports\n", encoding="utf8")
        for sources in ([], "empty.xl", ["empty.xl"], ["../api.xl"], ["missing.xl"]):
            with self.subTest(sources=sources), self.assertRaises(ValueError):
                artifact = dict(kind="source", xlSources=sources)
                (base / "xlang.package.json").write_text(
                    json.dumps(dict(name="xacme", artifact=artifact)), encoding="utf8")
                check_host(self.sdk, self.packages, {"xacme"}, {})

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
