"""Exercise the per-example provider selection used by the XOAUTH2 nonce lesson."""

import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import check_xhttp_client as client
import check_xoauth2_native as oauth


class ExampleDependencies(unittest.TestCase):
    def test_nonce_is_the_only_example_that_adds_jwt(self):
        with patch.object(oauth, "verify") as check:
            oauth.check(Path("xl"), Path("out"), True)
        options = check.call_args.kwargs
        self.assertEqual(options["peers"], ("xoauth2",))
        self.assertEqual(options["example_peers"], {"verify_login_nonce": ("xjwt",)})

    def exercise(self, root, *, unexpected=False):
        xl = root / "xl"
        for name in ("xl", "xlc.dll", "xl.dll", "libxlc.so", "libxl.so"):
            (root / name).write_bytes(b"fixture")
        libs = {}
        for package in ("xoauth2", "xjwt"):
            libs[package] = {}
            for mode in ("dynamic", "static"):
                path = root / (package + "." + mode)
                path.write_text(package + mode, encoding="utf8")
                libs[package][mode] = path.resolve()

        def run(command, cwd, env, expected=None, **kwargs):
            if command[0] == xl and command[1] == "build":
                mode = "dynamic" if cwd.name == "dynamic" else "static"
                rows = [libs["xoauth2"][mode]]
                if cwd.parent.name == "verify_login_nonce":
                    rows.append(libs["xjwt"][mode])
                files = [dict(path=str(p), sha256=client.sha256(p)) for p in rows]
                (cwd / "inputs.json").write_text(json.dumps(dict(complete=True, files=files)), encoding="utf8")
                command[-1].write_bytes(b"program")
            return expected or "version"

        def imports(image, cwd, env, execute):
            if cwd.name != "dynamic":
                return []
            extra = unexpected or cwd.parent.name == "verify_login_nonce"
            return ["xoauth2.dynamic"] + (["xjwt.dynamic"] if extra else [])

        with patch.object(client, "artifacts", side_effect=lambda path: libs[path.name]), \
                patch.object(client, "run", side_effect=run), patch.object(client, "binary_imports", side_effect=imports):
            client.verify(xl, root / "checks", False, 30, source_root=oauth.PACKAGE, peers=("xoauth2",),
                          contracts={}, examples={"verify_login_nonce": "ok", "choose_scope": "ok"},
                          example_peers={"verify_login_nonce": ("xjwt",)}, check_binding=False)

    def test_jwt_is_deployed_only_to_the_dynamic_nonce_case(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            self.exercise(root)
            checks = root / "checks"
            self.assertEqual(list(checks.rglob("xjwt.dynamic")), [checks / "verify_login_nonce/dynamic/xjwt.dynamic"])
            self.assertFalse(list(checks.rglob("*.static")))

    def test_another_case_cannot_silently_import_jwt(self):
        with TemporaryDirectory() as folder:
            with self.assertRaisesRegex(ValueError, "choose_scope dynamic has unexpected standalone imports"):
                self.exercise(Path(folder), unexpected=True)


if __name__ == "__main__":
    unittest.main()
