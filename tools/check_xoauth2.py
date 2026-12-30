"""Verify the xoauth2 source binding with a local OAuth2/OIDC test provider."""

import argparse
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import subprocess
import threading
from urllib.parse import parse_qs


ROOT = Path(__file__).resolve().parents[1]
BINDINGS = ROOT / "lib/bindings"
PACKAGE = BINDINGS / "xoauth2"
FIXTURES = BINDINGS / "xjwt/test/fixtures"
BASELINE = ROOT / "dev/extlibs/xrt-integration/upstream.json"

EXAMPLES = {
    "google_login_options": "Google openid email profile",
    "refresh_with_callback": "3600 false true",
    "request_over_loopback": "200 local",
    "mock_provider": "local",
    "wechat_profile": "Local",
    "reuse_transport": "true 0",
    "borrow_engine": "true",
    "select_provider": "GitHub authorization URL prepared locally",
    "choose_scope": "preview profile\nselected email",
    "verify_login_nonce": "verified reader-7\nalready used true",
    "reset_client": "Client reset and configured for a new provider",
    "prepare_pkce": "PKCE S256 pair prepared",
    "build_authorization_url": "Authorization URL includes PKCE, state and nonce",
}


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


class LocalProvider(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def send_json(self, status, value):
        body = json.dumps(value, separators=(",", ":")).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        if self.path != "/token":
            self.send_json(404, {"error": "unexpected endpoint"})
            return
        body = self.rfile.read(int(self.headers["Content-Length"])).decode("ascii")
        params = parse_qs(body)
        if params.get("client_id") != ["local-client"]:
            self.send_json(400, {"error": "unexpected client"})
            return
        if params.get("grant_type") == ["refresh_token"] and params.get("refresh_token") == ["local-refresh"]:
            self.send_json(200, {"access_token": "local-refreshed", "token_type": "Bearer"})
            return
        codes = params.get("code", [])
        verifier = params.get("code_verifier", [])
        if (params.get("grant_type") != ["authorization_code"]
                or len(codes) != 1 or codes[0].count(".") != 2
                or len(verifier) != 1 or re.fullmatch(r"[A-Za-z0-9_-]{43}", verifier[0]) is None):
            self.send_json(400, {"error": "unexpected authorization exchange"})
            return
        self.send_json(200, {
            "access_token": "local-access",
            "refresh_token": "local-refresh",
            "token_type": "Bearer",
            "scope": "openid profile",
            "expires_in": 300,
            "id_token": codes[0],
        })

    def do_GET(self):
        if self.path == "/jwks":
            self.send_json(200, json.loads((FIXTURES / "jwks-test.json").read_bytes()))
        elif self.path == "/profile" and self.headers.get("Authorization") == "Bearer local-access":
            self.send_json(200, {"sub": "fixture-user"})
        else:
            self.send_json(404, {"error": "unexpected endpoint or credentials"})


def run(command, cwd, env, expected=None):
    result = subprocess.run(command, cwd=cwd, env=env, capture_output=True,
                            encoding="utf-8", errors="replace", timeout=120)
    if result.returncode or (expected is not None and result.stdout.strip() != expected):
        raise RuntimeError(f"{' '.join(map(str, command))}\n{result.stdout}{result.stderr}")
    return result.stdout.strip()


def verify(xl, out):
    baseline = json.loads(BASELINE.read_text(encoding="utf-8"))
    product = baseline["products"]["xoauth2"]
    header = PACKAGE / "vendor/xoauth2.h"
    if sha256(header) != product["implementationHeader"]["sha256"]:
        raise ValueError("xoauth2.h differs from the pinned implementation")
    if sha256(PACKAGE / "vendor/LICENSE") != baseline["rootLicense"]["sha256"]:
        raise ValueError("xoauth2 LICENSE differs from the pinned license")
    native_constants = re.findall(r"^(?:#define +|[ \t]*)(XOAUTH2_(?:VERSION|ERROR|AUTH)_\w+)(?:\s*=\s*| +)(\d+)",
                                  header.read_text(encoding="utf-8"), re.M)
    language_constants = re.findall(r"^export const c_int (XOAUTH2_\w+) = (\d+)$",
                                    (PACKAGE / "src/xoauth2.xl").read_text(encoding="utf-8"), re.M)
    if len(native_constants) != 14 or sorted(native_constants) != sorted(language_constants):
        raise ValueError("xoauth2 public constants differ from the native declarations")

    base_env = dict(os.environ)
    base_env.pop("XLANG_PACKAGE_PATH", None)
    package_env = dict(base_env, XLANG_PACKAGE_PATH=str(BINDINGS))
    out.mkdir(parents=True, exist_ok=False)
    toolchain = [xl, *(xl.parent / name for name in
                       (("xl.dll", "xlc.dll") if os.name == "nt" else ("libxl.so", "libxlc.so")))]
    evidence = {
        "revision": baseline["revision"],
        "version": run([xl, "--version"], out, base_env),
        "toolchainSha256": {path.name: sha256(path) for path in toolchain},
        "checkedConstants": len(native_constants),
        "cases": {},
    }
    with ThreadingHTTPServer(("127.0.0.1", 0), LocalProvider) as server:
        worker = threading.Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            issuer = f"http://127.0.0.1:{server.server_port}"
            cases = [
                ("offline_utilities", [], "xoauth2 offline utilities checks passed"),
                ("loopback_login", [issuer, FIXTURES / "rsa-private-test.pem"],
                 "xoauth2 loopback login checks passed"),
            ]
            for name, inputs, expected in cases:
                source = PACKAGE / "test" / f"{name}.xl"
                arguments = ["--", *inputs] if inputs else []
                run([xl, "check", source], out, package_env, "ok")
                run([xl, "run", source, *arguments], out, package_env, expected)
                deployment = out / name
                deployment.mkdir()
                binary = deployment / ("check.exe" if os.name == "nt" else "check")
                report = out / f"{name}-input.json"
                run([xl, "build", source, "-o", binary, "--input-report", report], out, package_env)
                build_inputs = json.loads(report.read_text(encoding="utf-8"))
                loaded = {Path(item["path"]).resolve() for item in build_inputs["files"]}
                required = {header, PACKAGE / "xlang.package.json"}
                if name == "loopback_login":
                    required.add(BINDINGS / "xjwt/vendor/xjwt.h")
                if not build_inputs["complete"] or not required.issubset(loaded):
                    raise ValueError(f"{name} did not build with the pinned source packages")
                run([binary, *inputs], deployment, base_env, expected)
                evidence["cases"][name] = {
                    "passed": ["check", "JIT", "standalone AOT"],
                    "aotSha256": sha256(binary),
                    "inputReportSha256": sha256(report),
                }
                print(f"{name}: check, JIT and standalone AOT passed")
        finally:
            server.shutdown()
            worker.join()
    examples = {name + ".xl": expected for name, expected in EXAMPLES.items()}
    for name, expected in examples.items():
        run([xl, "run", PACKAGE / "examples" / name], out, package_env, expected)
    evidence["examples"] = list(examples)
    return evidence


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="new verification directory")
    args = parser.parse_args()
    try:
        out = args.out.resolve()
        evidence = verify(args.xl.resolve(), out)
        (out / "checks.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")
        print(out / "checks.json")
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"xoauth2 verification failed: {error}\n")


if __name__ == "__main__":
    main()
