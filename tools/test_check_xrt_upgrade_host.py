"""Validate staged host requirements before running any migrated program."""

import json
import os
import re
import shutil
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xrt_upgrade import acme_runtime_symbols, check_host, check_kit_host, digest, tree_hash


class HostRequirementsTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.sdk = Path(temp.name) / "sdk"
        self.sdk.mkdir()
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

    def kit(self):
        self.check()
        kit = self.sdk.parent / "kit"
        root = kit / "runtime"
        api = root / "extlibs/api"
        shutil.copytree(self.packages, root / "extlibs")
        provider = self.sdks["api"].copy()
        for kind, filename, manifest in (("static", "api.a", self.variant), ("shared", "api.so", self.main)):
            (api / filename).write_bytes(kind.encode())
            provider[kind] = dict(file=filename, sha256=digest(api / filename), manifestSha256=digest(manifest))
        row = dict(sha256=tree_hash(api), native=provider)
        report = dict(packages={"api": row}, runtimeSha256=tree_hash(root))
        compiler = self.sdk / "xl"
        compiler.write_bytes(b"not executable")
        return compiler, kit, self.sdk.parent / "report", report

    @patch("check_xrt_upgrade.XRT_BINDINGS", ("api",))
    def test_direct_kit_probe_only_reads_the_compiler_and_kit(self):
        compiler, kit, out, data = self.kit()
        receipt = kit / "report.json"
        receipt.write_text(json.dumps(data), encoding="utf8")
        self.assertTrue(check_kit_host(compiler, kit, out))
        self.assertEqual(list(out.iterdir()), [out / "host.json"])
        result = json.loads((out / "host.json").read_bytes())
        self.assertEqual(result["kitReportSha256"], digest(receipt))
        self.assertEqual(result["compilerSha256"], digest(compiler))
        self.assertEqual(result["runtimeSha256"], tree_hash(kit / "runtime"))
        self.assertEqual(set(result["runtimeSymbols"]), {"common", "dynamic", "static"})
        with self.assertRaises(FileExistsError):
            check_kit_host(compiler, kit, out)
        for folder in (kit, self.sdk):
            with self.assertRaisesRegex(ValueError, "outside both"):
                check_kit_host(compiler, kit, folder / "result")

    @patch("check_xrt_upgrade.XRT_BINDINGS", ("api",))
    def test_direct_kit_probe_rejects_partial_or_stale_kit(self):
        compiler, kit, out, data = self.kit()
        row = data["packages"]["api"]
        native = row["native"]
        bad = "0" * 64
        for target, field, value, why in (
                (data, "packages", {}, "unexpected distribution"),
                (data, "runtimeSha256", bad, "distribution changed"),
                (row, "sha256", bad, "package api"),
                (native, "sdkXrtHeaderSha256", bad, "restage api"),
                (native["static"], "manifestSha256", bad, "static provider"),
                (native["shared"], "sha256", bad, "shared provider"),
                (native["static"], "file", "../other.a", "invalid package path")):
            with self.subTest(field=field), patch.dict(target, {field: value}):
                (kit / "report.json").write_text(json.dumps(data), encoding="utf8")
                with self.assertRaisesRegex(ValueError, why):
                    check_kit_host(compiler, kit, out)
                self.assertFalse(out.exists())

    @patch("check_xrt_upgrade.XRT_BINDINGS", ("api",))
    def test_reject_kit_change_during_export_check(self):
        compiler, kit, out, data = self.kit()
        (kit / "report.json").write_text(json.dumps(data), encoding="utf8")

        def change(*_):
            (kit / "runtime/extlibs/api/api.a").write_bytes(b"changed")
            return ["common", "dynamic", "static"]

        self.exports.side_effect = change
        with self.assertRaisesRegex(ValueError, "changed during host check"):
            check_kit_host(compiler, kit, out)
        self.assertFalse(out.exists())

    def test_compiler_generated_callbacks_follow_the_installed_compiler(self):
        library = self.sdk / ("xlc.dll" if os.name == "nt" else "libxlc.so")
        library.write_bytes(b"compiler")
        legacy = "xl6SyncCallbackBeginV1"
        direct = "xl6SyncCallbackBeginDirectV1"
        compiler = [legacy]
        runtime = ["common", "static", "dynamic", legacy]
        self.exports.side_effect = lambda path, *_: compiler if path == library else runtime
        self.assertEqual(self.check()["synchronousCallbackSymbols"], [legacy])
        compiler.append(direct)
        with self.assertRaisesRegex(ValueError, "missing compiler callback exports " + direct):
            self.check()
        runtime.append(direct)
        host = self.check()
        self.assertEqual(host["compilerLibrarySha256"], digest(library))
        self.assertEqual(host["synchronousCallbackSymbols"], [legacy, direct])
        self.assertNotIn(direct, host["runtimeSymbols"])
        compiler.remove(direct)
        self.assertEqual(self.check()["synchronousCallbackSymbols"], [legacy])

    def test_view_reads_require_a_matched_runtime_only_for_new_compilers(self):
        library = self.sdk / ("xlc.dll" if os.name == "nt" else "libxlc.so")
        library.write_bytes(b"compiler")
        extract = "xl6ArrayExtractForeignViewV1"
        read = "xl6ArrayReadForeignViewV1"
        compiler = [extract]
        runtime = ["common", "static", "dynamic", extract]
        self.exports.side_effect = lambda path, *_: compiler if path == library else runtime
        self.assertNotIn("arrayReadSymbols", self.check())
        compiler.append(read)
        with self.assertRaisesRegex(ValueError, "missing compiler array read exports " + read):
            self.check()
        runtime.append(read)
        host = self.check()
        self.assertEqual(host["arrayReadSymbols"], [read])
        self.assertNotIn(read, host["runtimeSymbols"])
        self.assertEqual(host["synchronousCallbackSymbols"], [])
        compiler.remove(read)
        self.assertNotIn("arrayReadSymbols", self.check())

    def test_reject_unreadable_or_changed_compiler_library(self):
        library = self.sdk / ("xlc.dll" if os.name == "nt" else "libxlc.so")
        library.write_bytes(b"compiler")
        self.exports.side_effect = lambda path, *_: [] if path == library else ["common", "static", "dynamic"]
        with self.assertRaisesRegex(ValueError, "cannot read compiler exports"):
            self.check()

        def change(path, *_):
            if path == library:
                library.write_bytes(b"changed")
            return ["common", "static", "dynamic"]

        self.exports.side_effect = change
        with self.assertRaisesRegex(ValueError, "compiler library changed during host check"):
            self.check()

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
