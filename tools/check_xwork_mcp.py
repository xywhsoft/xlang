"""Exercise direct and runtime-managed MCP over isolated local stdio or loopback HTTP."""

import argparse
import contextlib
from http.server import BaseHTTPRequestHandler, HTTPServer
import runpy
import threading
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

from check_xwork import PACKAGE, PEERS, check_installed
from check_xhttp_policy import artifacts


EXPECTED = "xwork local MCP stdio, proxy lifetime, managed resources and disconnect passed"
# Two explicit calls and one invocation through an agent after client.close().
# Invalid JSON shapes and missing required arguments never reach the peer.
METHODS = [
    "initialize", "notifications/initialized", "tools/list", "tools/list",
    "tools/call", "tools/call", "tools/call",
    "initialize", "notifications/initialized", "tools/list",
    # Each restore that gets past the local checks rediscovers the definition.
    # Schema budget, effects, definition, wire name, restore, idempotent restore.
    *(["tools/list"] * 6),
    "resources/list",
]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


@contextlib.contextmanager
def local_http(peer, trace):
    """One simulated 401 before discovery. Log methods only."""
    handle = runpy.run_path(str(peer))["handle"]
    methods = []
    errors = []

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_POST(self):
            content = self.rfile.read(int(self.headers.get("Content-Length", "0")))
            message = json.loads(content)
            method = message["method"]
            expected = "Demo refreshed" if methods else "Demo first"
            if self.path != "/mcp" or self.headers.get_all("Authorization") != [expected]:
                errors.append("unexpected endpoint or authorization")
            methods.append(method)
            data = b""
            if len(methods) == 1:
                status = 401
            elif "id" not in message:
                status = 202
            else:
                if method == "server/discover":
                    result = {"supportedVersions": ["2026-07-28"], "capabilities": {"tools": {}}}
                else:
                    result = handle(method, message.get("params", {}))
                result.update(resultType="complete", ttlMs=60000, cacheScope="private")
                data = json.dumps({"jsonrpc": "2.0", "id": message["id"], "result": result}).encode()
                status = 200
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            if data:
                self.wfile.write(data)

    with HTTPServer(("127.0.0.1", 0), Handler) as server:
        thread = threading.Thread(target=server.serve_forever, args=(0.05,), daemon=True)
        thread.start()
        try:
            yield [f"http://127.0.0.1:{server.server_port}/mcp"]
        finally:
            server.shutdown()
            thread.join()
            trace.write_text("".join(method + "\n" for method in methods), encoding="utf8")
    if errors:
        raise ValueError(errors)


def verify_book_service(xl, source, out):
    """Exercise the service-only JIT branch without the client's packages."""
    from check_xrt_examples import stage_toolchain

    version = "2025-06-18"
    requests = [
        dict(id=1, method="initialize", params={"protocolVersion": version,
             "capabilities": {}, "clientInfo": {"name": "reader", "version": "1.0"}}),
        dict(method="notifications/initialized"),
        dict(id=2, method="tools/list", params={}),
        dict(id=3, method="tools/call", params={"name": "count", "arguments": {}}),
    ]
    wire = "".join(json.dumps(dict(jsonrpc="2.0", **row)) + "\n" for row in requests)
    with TemporaryDirectory(dir=out, prefix="books-") as scratch:
        root = Path(scratch)
        stage_toolchain(xl, root)
        lesson = root / source.name
        shutil.copyfile(source, lesson)
        env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("XLANG_", "XL6_"))}
        env.update(TMPDIR=scratch, TEMP=scratch, TMP=scratch)
        command = [root / xl.name, "run", lesson, "-DXWORK_BOOK_SERVICE", "--", "--book-service"]
        proc = subprocess.run(command, cwd=root, env=env, timeout=180, capture_output=True,
                              input=wire, encoding="utf8")
        if proc.returncode or proc.stderr:
            raise ValueError(f"MCP service JIT failed ({proc.returncode}): {proc.stderr[-500:]}")
        rows = [json.loads(line) for line in proc.stdout.splitlines()]
        if ([row["id"] for row in rows] != [1, 2, 3] or any(row["jsonrpc"] != "2.0" for row in rows)
                or rows[0]["result"]["protocolVersion"] != version
                or [tool["name"] for tool in rows[1]["result"]["tools"]] != ["count"]
                or rows[2]["result"] != {"content": [{"type": "text", "text": "three books"}], "isError": False}):
            raise ValueError("unexpected MCP book service reply")
        return dict(source=digest(lesson), output=hashlib.sha256(proc.stdout.encode()).hexdigest())


def verify(xl, out, source, http=False):
    out.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ)
    env.pop("XLANG_PACKAGE_PATH", None)
    if source:
        env["XLANG_PACKAGE_PATH"] = str(PACKAGE.parent)
    else:
        check_installed(xl.parent / "extlibs")
    folder = PACKAGE / "test/mcp"
    program = folder / ("http.xl" if http else "stdio.xl")
    peer = folder / "peer.py"
    methods = ["server/discover", "server/discover", "tools/list"] if http else METHODS
    expected = "xwork local MCP HTTP authorization and one refresh passed" if http else EXPECTED
    report = {"compiler": digest(xl), "program": digest(program), "peer": digest(peer), "cases": {}}

    if not http:
        report["bookService"] = verify_book_service(xl, PACKAGE / "examples/mcp_stdio_count.xl", out)
    for mode in (("source",) if source else ("static", "dynamic")):
        with TemporaryDirectory(dir=out, prefix=mode + "-") as scratch:
            work = Path(scratch)
            compile_env = dict(env, TEMP=scratch, TMP=scratch, TMPDIR=scratch)
            flags = [] if source else ["--native-linkage", mode]
            inputs = work / "inputs.json"
            image = work / ("check.exe" if os.name == "nt" else "check")
            subprocess.run([xl, "build", program, *flags, "--input-report", inputs, "-o", image],
                           cwd=work, env=compile_env, timeout=600, check=True)
            manifest = json.loads(inputs.read_bytes())
            recorded = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in manifest["files"]}
            if not manifest["complete"] or recorded.get(program) != digest(program):
                raise ValueError("incomplete MCP program input report")
            runtime_env = dict(compile_env)
            for name in PEERS:
                if source:
                    path = PACKAGE.parent / name / "vendor" / (name + ".h")
                else:
                    path = artifacts(xl.parent / "extlibs" / name)[mode]
                if recorded.get(path) != digest(path):
                    raise ValueError(f"unverified {mode} dependency: {path}")
                if mode == "dynamic":
                    shutil.copy2(path, work / path.name)
                    if os.name != "nt":
                        runtime_env["LD_LIBRARY_PATH"] = str(work)
            case = {"inputs": digest(inputs), "image": digest(image)}
            for kind, prefix in [("jit", [xl, "run", program, *flags, "--"]), ("standalone", [image])]:
                trace = work / (kind + ".log")
                server = local_http(peer, trace) if http else contextlib.nullcontext([sys.executable, peer, trace])
                with server as arguments:
                    proc = subprocess.run([*prefix, *arguments], cwd=work,
                                          env=compile_env if kind == "jit" else runtime_env,
                                          timeout=600, capture_output=True, encoding="utf8", errors="replace")
                if proc.returncode or proc.stdout.strip() != expected:
                    raise ValueError(f"{kind} {mode}: {proc.returncode}\n{proc.stdout}\n{proc.stderr}")
                actual = trace.read_text(encoding="utf8").splitlines()
                if actual != methods:
                    raise ValueError(f"{kind} {mode} protocol mismatch: {actual}")
                case[kind] = digest(trace)
                print(f"MCP {mode} {kind} OK", flush=True)
            report["cases"][mode] = case
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--source", action="store_true")
    parser.add_argument("--http", action="store_true")
    args = parser.parse_args()
    verify(args.xl.resolve(), args.out.resolve(), args.source, args.http)
