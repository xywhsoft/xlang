"""Check that a server test cannot silently use an old precompiled adapter."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from check_xhttp_server import ADAPTERS, CONTRACTS, check, check_server_adapters
from check_xjwt import sha256


class ServerAdapterTests(unittest.TestCase):
    def setUp(self):
        scratch = TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        base = Path(scratch.name)
        self.source = base / "source"
        self.root = base / "sdk/extlibs"
        self.http = self.root / "xhttp"
        self.sdk = self.root.parent / "include"
        self.build = base / "build.json"
        replacement = patch("check_xhttp_server.BINDINGS", self.source)
        replacement.start()
        self.addCleanup(replacement.stop)
        for name in ADAPTERS:
            for root in (self.root, self.source):
                self.write(root / "xhttp-server" / name, "adapter")
        self.write(self.source / "xhttp/native/server.c", "source")
        self.write(self.source / "xhttp/xlang.package.json",
                   json.dumps({"artifact": {"cSources": ["native/xhttp.c", "native/server.c"]}}))
        self.manifest = self.http / "xlang.package.json"

    @staticmethod
    def write(path, value):
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(value.encode())
        return sha256(path)

    def precompile(self):
        variant = "native/static/xlang.package.json"
        image = "native/provider"
        bridge = "native/libxhttp_adapters.a"
        dynamic = self.write(self.http / image, "provider")
        archive = self.write(self.http / "native/static/all.a", "combined")
        self.report = {
            "archiveSha256": archive,
            "imageSha256": dynamic,
            "adapterArchiveSha256": self.write(self.http / bridge, "compiled"),
            "upstreamSha256": self.write(self.http / "vendor/xhttp.h", "upstream"),
            "sdkSha256": self.write(self.sdk / "xrt.h", "sdk"),
            "runtimeDeclarations": {name: self.write(self.sdk / "__xl_runtime" / name, name)
                                    for name in ("xrt_decl.h", "xruntime_decl.h")},
            "adapterSources": {"server.c": sha256(self.source / "xhttp/native/server.c")},
            "variantManifestSha256": self.write(self.http / variant, json.dumps({
                "native": {"sha256": archive}, "links": ["all.a"]})),
            "manifestSha256": self.write(self.manifest, json.dumps({
                "native": {"sha256": dynamic, "variants": {"static": variant}},
                "artifact": {"cSources": []}, "links": [image, bridge]})),
        }
        self.write(self.build, json.dumps(self.report))

    def test_source_adapter_must_be_linked_and_current(self):
        source = self.http / "native/server.c"
        self.write(self.manifest, json.dumps({"artifact": {"cSources": ["native/server.c"]}}))
        self.write(source, "source")
        check_server_adapters(self.root)
        self.write(source, "old")
        with self.assertRaisesRegex(ValueError, "stale"):
            check_server_adapters(self.root)
        self.write(self.manifest, json.dumps({"artifact": {"cSources": ["other.c"]}}))
        with self.assertRaisesRegex(ValueError, "does not compile"):
            check_server_adapters(self.root)

    def test_missing_or_unrelated_report(self):
        self.precompile()
        check_server_adapters(self.root, self.build)
        with self.assertRaisesRegex(ValueError, "--xhttp-build"):
            check_server_adapters(self.root)
        for field in self.report:
            with self.subTest(field=field):
                self.write(self.build, json.dumps({**self.report, field: "other"}))
                with self.assertRaises(ValueError):
                    check_server_adapters(self.root, self.build)

    def test_equivalent_package_paths(self):
        self.precompile()
        check_server_adapters(self.root / ".." / self.root.name, self.build)

    def test_external_variant_and_provider_are_rejected(self):
        self.precompile()
        original = self.manifest.read_bytes()
        paths = ("native/static/xlang.package.json", "native/provider")
        for path in paths:
            with self.subTest(path=path):
                manifest = json.loads(original)
                outside = self.root / "sibling" / path
                self.write(outside, (self.http / path).read_text(encoding="utf8"))
                if path.endswith(".json"):
                    manifest["native"]["variants"]["static"] = "../sibling/" + path
                else:
                    manifest["links"][0] = "../sibling/" + path
                self.report["manifestSha256"] = self.write(self.manifest, json.dumps(manifest))
                self.write(self.build, json.dumps(self.report))
                with self.assertRaisesRegex(ValueError, "outside"):
                    check_server_adapters(self.root, self.build)

    def test_changed_source_or_archive(self):
        self.precompile()
        for path in (self.source / "xhttp/native/server.c", self.http / "native/libxhttp_adapters.a",
                     self.http / "native/static/all.a", self.http / "native/provider",
                     self.sdk / "__xl_runtime/xrt_decl.h", self.root / "xhttp-server/native/server.c",
                     self.root / "xhttp-server/src/static.xl", self.root / "xhttp-server/include/xlang_http_static.h"):
            with self.subTest(path=path):
                before = path.read_bytes()
                path.write_bytes(b"old")
                with self.assertRaises(ValueError):
                    check_server_adapters(self.root, self.build)
                path.write_bytes(before)


class ServerHandoffTests(unittest.TestCase):
    def test_installed_run_requires_success_in_the_shared_caller(self):
        for indexed_only in (True, False):
            with self.subTest(indexed_only=indexed_only), patch("check_xhttp_server.check_server_adapters"), \
                    patch("check_xhttp_server.verify") as programs, patch("check_xhttp_server.verify_shared") as shared:
                shared.side_effect = RuntimeError("export returned zero")
                with self.assertRaisesRegex(RuntimeError, "export returned zero"):
                    check(Path("xl"), Path("out"), False, 120, indexed_only=indexed_only)
                case = "indexed_handoff"
                options = programs.call_args.kwargs
                self.assertEqual(options["contracts"], {case: CONTRACTS[case]} if indexed_only else CONTRACTS)
                self.assertEqual(bool(options["examples"]), not indexed_only)
                self.assertEqual(options["check_binding"], not indexed_only)
                shared.assert_called_once_with(Path("xl"), Path("out/shared-indexed"), "xhttp-server",
                                               case, CONTRACTS[case])

    def test_source_run_does_not_require_an_installed_module(self):
        with patch("check_xhttp_server.verify") as programs, patch("check_xhttp_server.verify_shared") as shared:
            check(Path("xl"), Path("out"), True, 120, indexed_only=True)
            self.assertEqual(set(programs.call_args.kwargs["contracts"]), {"indexed_handoff"})
            shared.assert_not_called()


if __name__ == "__main__":
    unittest.main()
