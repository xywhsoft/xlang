import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from check_xhttp_fragments import BINDINGS, check, digest, fragment, prepare


class FragmentChecks(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.target = Path(directory.name) / "examples"
        self.examples = BINDINGS / "xhttp-server/examples"

    def test_only_limit_http_read(self):
        source = (b"// auto part = peer.recv(99, 5000)\r\n"
                  b"\tauto part = peer.recv(256, 10000)\r\n"
                  b"\tauto chunk = peer.recv(5, 5000)\r\n")
        self.assertEqual(fragment(source), source.replace(b"256", b"1"))

    def test_no_false_pass_for_unsupported_or_ambiguous_read(self):
        line = b"auto part = client.recv(128, 5000)\n"
        for data in (b"", line + line, line.replace(b"128", b"1"), b"peer.recv(5, 5000)"):
            with self.subTest(data=data), self.assertRaises(ValueError):
                fragment(data)

    def test_full_set_includes_tls_binary_and_streaming(self):
        sources = prepare(self.examples, self.target, [])
        self.assertGreaterEqual(len(sources), 27)
        self.assertTrue({"serve_shared_site", "route_https_over_loopback", "send_server_events",
                         "upgrade_echo_tls", "send_prepared_response", "stream_upload_over_loopback"} <= sources.keys())
        self.assertNotIn("observe_connection", sources)
        self.assertNotIn("relay_connection", sources)
        for name in sources:
            original = (self.examples / (name + ".xl")).read_bytes()
            self.assertEqual((self.target / (name + ".xl")).read_bytes(), fragment(original))

    def test_eof_probe_does_not_hide_another_read(self):
        examples = self.target.parent / "input"
        examples.mkdir()
        program = examples / "relay_connection.xl"
        eof = b"    assert client.recv(1, 10000).length == 0\r\n"
        program.write_bytes(eof)
        with self.assertRaisesRegex(ValueError, "inapplicable"):
            prepare(examples, self.target, [program.stem])
        program.write_bytes(eof + b"    auto payload = client.recv(64, 5000)\n")
        with self.assertRaisesRegex(ValueError, "expected one HTTP read"):
            prepare(examples, self.target, [])
        program.write_bytes(eof + b"    auto part = client.recv(64, 5000)\n")
        self.assertIn(program.stem, prepare(examples, self.target, []))
        self.assertEqual((self.target / program.name).read_bytes(),
                         eof + b"    auto part = client.recv(1, 5000)\n")

    def test_client_paths_include_direct_reads_and_shared_peer(self):
        examples = BINDINGS / "xhttp-client/examples"
        sources = prepare(examples, self.target, [], "xhttp-client")
        self.assertGreaterEqual(len(sources), 17)
        self.assertNotIn("retain_client_policy", sources)
        for name in ("follow_redirect", "send_binary_methods", "pause_sse", "reconnect_sse",
                     "reuse_connection", "keep_request_snapshot"):
            path = name + ".xl"
            self.assertIn(name, sources)
            self.assertEqual((examples / path).read_bytes(), (self.target / path).read_bytes())
        for path in ("get_over_loopback.xl", "post_over_loopback.xl", "fixtures/http_peer.xl",
                     "receive_sse_over_loopback.xl", "upgrade_tcp_over_loopback.xl"):
            self.assertEqual((self.target / path).read_bytes(), fragment((examples / path).read_bytes()))

    def test_selection_preserves_helpers_and_does_not_overwrite(self):
        cases = ["serve_shared_site", "serve_virtual_host_tls"]
        self.assertEqual(set(prepare(self.examples, self.target, cases)), set(cases))
        for name in ("tls_lesson_identity", "open_site_index", "read_file_body", "upgrade_echo"):
            filename = name + ".xl"
            self.assertEqual((self.target / filename).read_bytes(), (self.examples / filename).read_bytes())
        with self.assertRaises(FileExistsError):
            prepare(self.examples, self.target, cases)

    def test_remove_compiler_outputs_on_success_and_failure(self):
        compiler = self.target.parent / "xl"
        compiler.write_bytes(b"test compiler")

        def compile_example(xl, source, packages, folder, timeout, **kw):
            folder.mkdir()
            (folder / "partial").write_bytes(b"build")
            if fail:
                raise ValueError("compile error")
            return {"sourceSha256": digest(source)}

        for fail in (False, True):
            out = self.target.parent / str(fail)
            with self.subTest(fail=fail), patch("check_xhttp_fragments.check_program", compile_example):
                if fail:
                    with self.assertRaisesRegex(ValueError, "compile error"):
                        check(compiler, self.examples, out, ["default_route"], 1)
                    self.assertEqual(list(out.iterdir()), [])
                else:
                    check(compiler, self.examples, out, ["default_route"], 1)
                    self.assertEqual(list(out.iterdir()), [out / "report.json"])
                    self.assertEqual(json.loads((out / "report.json").read_bytes())["passed"], 1)
                self.assertTrue(compiler.is_file())

    def test_cross_package_identity_must_be_a_compiler_input(self):
        compiler = self.target.parent / "xl"
        compiler.write_bytes(b"test compiler")
        identity = "xhttp-server/examples/tls_lesson_identity.xl"
        expected = digest(BINDINGS / identity)
        examples = BINDINGS / "xhttp-client/examples"
        names = ["resume_https", "upgrade_tls_over_loopback"]

        def compile_example(xl, source, packages, folder, timeout, **kw):
            folder.mkdir()
            helper = (source.parent / "../.." / identity).resolve()
            self.assertTrue(helper.is_relative_to(out.resolve()))
            self.assertEqual(digest(helper), expected)
            row = {"path": str(helper), "sha256": fingerprint}
            inputs = {"files": [row] if fingerprint else []}
            (folder / "inputs.json").write_text(json.dumps(inputs), encoding="utf8")
            return {"sourceSha256": digest(source)}

        for label, fingerprint in (("missing", ""), ("wrong", "0" * 64), ("valid", expected)):
            out = self.target.parent / label
            with self.subTest(label=label), patch("check_xhttp_fragments.check_program", compile_example):
                if label == "valid":
                    check(compiler, examples, out, names, 1, "xhttp-client")
                    report = json.loads((out / "report.json").read_bytes())
                    self.assertEqual(set(report["cases"]), set(names))
                    for case in report["cases"].values():
                        self.assertEqual(case["tlsIdentitySha256"], expected)
                    self.assertEqual(list(out.iterdir()), [out / "report.json"])
                else:
                    with self.assertRaisesRegex(ValueError, "unexpected TLS lesson identity"):
                        check(compiler, examples, out, names, 1, "xhttp-client")
                    self.assertEqual(list(out.iterdir()), [])

    def test_invalid_selection_fails_before_copy(self):
        for name in ("missing", "../default_route", "observe_connection", "share_static_pool"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                prepare(self.examples, self.target, [name])
        self.assertFalse(self.target.exists())


if __name__ == "__main__":
    unittest.main()
