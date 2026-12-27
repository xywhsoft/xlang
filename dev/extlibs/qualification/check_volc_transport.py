"""Exercise the legacy Volc clients over verified loopback TLS with only synthetic data."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import hmac
import json
import os
from pathlib import Path
import re
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
from threading import Event
from urllib.parse import quote, urlencode

from check_volc import HERE, ROOT, inputs, suite

sys.path.insert(0, str(ROOT / "tools"))
from check_xrt_volc_transport import fixture


PROGRAM = HERE / "volc_loopback.xl"
VERIFIER = ROOT / "test/xrt/volc_test_client.h"
EXPECTED = "volc loopback ok\n"


def prepare(packages, staged, names, host):
    """Replace the two fixed destinations and trust store only inside this test copy."""
    for name in names:
        shutil.copytree(packages / name, staged / name)
    folder = staged / "volc.core"
    manifest = folder / "xlang.package.json"
    data = json.loads(manifest.read_bytes())
    data["artifact"]["xrtModules"].append("XRT_MODULE_X509_STORE_FILE")
    manifest.write_text(json.dumps(data, indent=4) + "\n", encoding="utf-8")
    shutil.copyfile(VERIFIER, folder / VERIFIER.name)
    source = folder / "x_volc_core_native.c"
    text = source.read_text(encoding="utf-8-sig")
    header = '#include "../xhttp.client/include/xhttp_client_package.h"'
    edits = [
        (header, header + '\n#include "volc_test_client.h"', 1),
        ("client = xrtHttpClientCreate(engine, &client_cfg);", "client = fixtureHttpClient(engine, &client_cfg);", 1),
        ('#define XVOLC_CORE_VERSION "0.1.0"', '#define XVOLC_CORE_VERSION "0.1.0-loopback"', 1),
        ('x_volc_core_request("POST", "open.volcengineapi.com"', f'x_volc_core_request("POST", "{host}"', 2),
        ('x_volc_core_request("GET", "sts.volcengineapi.com"', f'x_volc_core_request("GET", "{host}"', 1),
    ]
    for old, new, count in edits:
        if text.count(old) != count:
            raise ValueError("Unexpected Volc endpoint or verifier setup")
        text = text.replace(old, new)
    source.write_text(text, encoding="utf-8")


def scenarios():
    def reply(identifier, result=None, error=None):
        doc = {"ResponseMetadata": {"RequestId": identifier}}
        if error:
            doc["ResponseMetadata"]["Error"] = error
        if result is not None:
            doc["Result"] = result
        return json.dumps(doc, ensure_ascii=False).encode()

    product = {"ProductId": "茶"}
    yield "ListPod", product, 200, reply("one", {"PodId": "示例"})
    yield "DetailPod", dict(product, PodId="pod-1"), 400, reply("two", error={
        "Code": "InvalidParameter", "CodeN": 42, "Message": "请重试"})
    yield "AssumeRole", 900, 200, reply("three", {"Credentials": {
        "AccessKeyId": "fixture", "SecretAccessKey": "sample", "SessionToken": "fixture-session",
        "ExpiredTime": "2030-01-01T00:00:00Z"}})
    yield "ListHost", {}, 200, reply("four", [])
    yield "AssumeRole", 3600, 403, reply("five", error={"Code": "Denied"})
    for task, state in (("finished", 10), ("finished", 100), ("pending", 10), ("failed", None)):
        data = reply(task, {"TaskResult": state}) if state else reply(task, error={"Code": "TaskFailed"})
        yield "GetTaskInfo", dict(product, TaskId=task), 200, data
    yield "Binary", {}, 200, reply("binary") + b"\0tail"
    yield "Slow", {}, None, None
    yield "ListPod", product, 200, reply("last")


def verify_request(stream, host, action, payload):
    sts = action == "AssumeRole"
    method, service = ("GET", "sts") if sts else ("POST", "ACEP")
    params = {"Action": action, "Version": "2018-01-01" if sts else "2023-10-30"}
    if sts:
        params.update(DurationSeconds=payload, RoleSessionName="work shop", RoleTrn="trn:iam::123:role/demo")
    query = urlencode(sorted(params.items()), quote_via=quote)
    if stream.readline(4096) != f"{method} /?{query} HTTP/1.1\r\n".encode():
        raise ValueError(f"wrong request line for {action}")
    headers = {}
    for _ in range(64):
        line = stream.readline(4096)
        if line == b"\r\n":
            break
        key, value = line.split(b":", 1)
        key = key.lower().decode("ascii")
        if key in headers:
            raise ValueError("duplicate header")
        headers[key] = value.strip().decode("ascii")
    else:
        raise ValueError("too many headers")
    size = int(headers.get("content-length", 0))
    if not 0 <= size <= 4096:
        raise ValueError("invalid payload length")
    body = stream.read(size)
    if len(body) != size or (body != b"" if sts else json.loads(body) != payload):
        raise ValueError(f"wrong payload for {action}")
    date = headers["x-date"]
    if not re.fullmatch(r"\d{8}T\d{6}Z", date):
        raise ValueError("missing timestamp")
    digest = hashlib.sha256(body).hexdigest()
    fields = {"content-type": "application/x-www-form-urlencoded" if sts else "application/json",
              "host": host, "x-content-sha256": digest, "x-date": date}
    if not sts and action != "ListHost":
        fields["x-security-token"] = "fixture-token"
    if ("x-security-token" in headers) != ("x-security-token" in fields):
        raise ValueError("session header mismatch")
    if any(headers.get(k) != v for k, v in fields.items()):
        raise ValueError("signed field mismatch")
    # Recompute from the expected request and the bytes actually received.
    block = "".join(f"{k}:{v}\n" for k, v in sorted(fields.items()))
    names = ";".join(sorted(fields))
    canonical = f"{method}\n/\n{query}\n{block}\n{names}\n{digest}"
    parts = [date[:8], "cn-north-1", service, "request"]
    scope = "/".join(parts)
    message = f"HMAC-SHA256\n{date}\n{scope}\n{hashlib.sha256(canonical.encode()).hexdigest()}"
    key = b"fixture-key"
    for part in parts:
        key = hmac.digest(key, part.encode(), "sha256")
    signature = hmac.digest(key, message.encode(), "sha256").hex()
    expected = f"HMAC-SHA256 Credential=fixture-id/{scope}, SignedHeaders={names}, Signature={signature}"
    if not hmac.compare_digest(headers["authorization"], expected):
        raise ValueError(f"authorization mismatch for {action}")


def respond(listener, context, host, stop, events):
    for action, payload, status, data in scenarios():
        while not stop.is_set():
            try:
                connection, _ = listener.accept()
                break
            except socket.timeout:
                continue
        else:
            raise ValueError(f"missing request for {action}")
        connection.settimeout(12)
        with connection, context.wrap_socket(connection, server_side=True) as peer:
            with peer.makefile("rb") as stream:
                verify_request(stream, host, action, payload)
                events.append({"action": action, "status": status, "tls": peer.version()})
                if status is None:
                    # No response. Only a client deadline should finish this call.
                    try:
                        if stream.read(1):
                            raise ValueError("unexpected data while waiting for the deadline")
                    except ConnectionResetError:
                        pass
                else:
                    peer.sendall(f"HTTP/1.1 {status} Test\r\nContent-Length: {len(data)}\r\n"
                                 "Connection: close\r\n\r\n".encode() + data)


def run(cli, packages, openssl, root, repeats):
    trust = root / "trust"
    trust.mkdir()
    fixture(openssl, trust)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(trust / "server.pem", trust / "server.key")
    before = inputs(cli, packages)
    staged = root / "extlibs"
    with socket.socket() as listener, ThreadPoolExecutor(1) as pool:
        listener.bind(("127.0.0.1", 0))
        listener.settimeout(0.25)
        listener.listen(3)
        host = "127.0.0.1:%d" % listener.getsockname()[1]
        prepare(packages, staged, before["trees"], host)
        testing = inputs(cli, staged)
        if {n for n in testing["trees"] if testing["trees"][n] != before["trees"][n]} != {"volc.core"}:
            raise ValueError("unexpected changes to local fixture")
        env = dict(os.environ, SSL_CERT_FILE=str(trust / "root.pem"), XLANG_PACKAGE_PATH=str(staged),
                   TEMP=str(root), TMP=str(root), TMPDIR=str(root),
                   PATH=str(cli.parent) + os.pathsep + os.environ.get("PATH", ""))
        env.pop("SSL_CERT_DIR", None)
        binary = root / ("test.exe" if os.name == "nt" else "test")
        commands = [("check", [cli, "check", PROGRAM]), ("build", [cli, "build", PROGRAM, "-o", binary]),
                    ("jit", [cli, "run", PROGRAM])]
        commands.extend((f"standalone-{n + 1}", [binary]) for n in range(repeats))
        steps = {}
        for name, cmd in commands:
            exercise = name not in ("check", "build")
            events = []
            stop = Event()
            if exercise:
                job = pool.submit(respond, listener, context, host, stop, events)
            try:
                proc = subprocess.run(cmd, cwd=root, env=env, capture_output=True, text=True,
                                      encoding="utf-8", errors="replace", timeout=360)
            finally:
                stop.set()
            step = {"exit": proc.returncode, "stdout": proc.stdout[:160], "stderr": proc.stderr[:500]}
            steps[name] = step
            passed = not proc.returncode and not proc.stderr
            if exercise:
                try:
                    job.result(timeout=20)
                except Exception as error:
                    step["peerError"] = str(error)[:160]
                    passed = False
                step["events"] = events
                passed = passed and proc.stdout == EXPECTED and len(events) == len(list(scenarios()))
            print("PASS" if passed else "FAIL", name, len(events), flush=True)
            if not passed:
                print(json.dumps(step, ensure_ascii=False), flush=True)
                break
    stable = before == inputs(cli, packages) and testing == inputs(cli, staged)
    return {"inputs": before, "fixture": testing, "inputsUnchanged": stable, "steps": steps,
            "programSha256": suite.sha256(PROGRAM), "verifierSha256": suite.sha256(VERIFIER),
            "passed": passed and stable and len(steps) == len(commands)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, default=suite.RUNTIME / "xl.exe")
    parser.add_argument("--packages", type=Path, default=suite.RUNTIME / "extlibs")
    parser.add_argument("--openssl", default="openssl")
    parser.add_argument("--repeats", type=int, default=1)
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    if args.repeats < 1:
        parser.error("at least one standalone run is required")
    work = ROOT / "build/test"
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="volc-tls-", dir=work) as temp:
        result = run(args.cli.resolve(), args.packages.resolve(), args.openssl, Path(temp), args.repeats)
    if args.report:
        args.report.write_text(json.dumps(result, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return int(not result["passed"])


if __name__ == "__main__":
    raise SystemExit(main())
