"""Exercise the Volc HTTP transport with a private, temporary TLS peer."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import socket
import ssl
import subprocess
from concurrent.futures import ThreadPoolExecutor
from tempfile import TemporaryDirectory
from threading import Event

from check_xjwt import ROOT, sha256
from check_xrt_http_apps import selected_packages
from check_xrt_package_inputs import member


def serve(server, context, stopped):
    server.settimeout(0.5)
    results = []
    for action, status, response in (("Read", b"200 OK", b"ok"), ("Reject", b"400 Bad Request", b"bad")):
        while not stopped.is_set():
            try:
                raw, _ = server.accept()
                break
            except socket.timeout:
                continue
        else:
            raise RuntimeError("loopback request did not arrive")
        with raw:
            raw.settimeout(120)
            with context.wrap_socket(raw, server_side=True) as peer, peer.makefile("rb") as stream:
                line = stream.readline(2048).decode("ascii").strip()
                expected = f"POST /demo?Action={action}&Version=2020-01-01 HTTP/1.1"
                if line != expected:
                    raise ValueError(f"unexpected request line: {line!r}")
                headers = {}
                for _ in range(64):
                    line = stream.readline(4096)
                    if line == b"\r\n":
                        break
                    key, value = line.split(b":", 1)
                    headers[key.lower()] = value.strip()
                else:
                    raise ValueError("too many request headers")
                body = b'{"value":7}'
                if (headers[b"host"] != b"127.0.0.1:%d" % server.getsockname()[1]
                        or headers[b"content-type"] != b"application/json"
                        or int(headers[b"content-length"]) != len(body)
                        or not re.fullmatch(rb"\d{8}T\d{6}Z", headers[b"x-date"])
                        or headers[b"x-content-sha256"] != hashlib.sha256(body).hexdigest().encode()
                        or b"fixture-id/" not in headers[b"authorization"]
                        or stream.read(len(body)) != body):
                    raise ValueError("unexpected signed request fields or body")
                peer.sendall(b"HTTP/1.1 " + status + b"\r\nContent-Length: %d\r\n" % len(response)
                             + b"Connection: close\r\n\r\n" + response)
                results.append(dict(action=action, status=int(status[:3]), tls=peer.version()))
    return results


def exercise(command, trust, work, timeout=240, *, local_images=False):
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(trust / "server.pem", trust / "server.key")
    env = dict(os.environ, SSL_CERT_FILE=str(trust / "root.pem"))
    for key in ("SSL_CERT_DIR", "XLANG_PACKAGE_PATH", "XLANG_SDK_ROOT"):
        env.pop(key, None)
    if local_images and os.name != "nt":
        env["LD_LIBRARY_PATH"] = str(work)
    with socket.socket() as listener, ThreadPoolExecutor(1) as pool:
        listener.bind(("127.0.0.1", 0))
        listener.listen(2)
        stopped = Event()
        job = pool.submit(serve, listener, context, stopped)
        try:
            run = subprocess.run([*command, str(listener.getsockname()[1])], cwd=work, env=env,
                                 timeout=timeout, capture_output=True, text=True, encoding="utf8")
        finally:
            stopped.set()
        if run.returncode or run.stdout.strip() != "volc.core loopback 200 400" or run.stderr:
            if job.done() and job.exception():
                raise ValueError(f"loopback peer: {job.exception()}; client: {run.stdout} {run.stderr}")
            code = f"{run.returncode} (0x{run.returncode & 0xffffffff:08X})"
            raise RuntimeError(f"client exited {code}: {run.stdout} {run.stderr}")
        return job.result()


def fixture(openssl, folder):
    """Create a loopback-only issuer and leaf. The caller owns the temporary directory."""
    (folder / "leaf.cnf").write_text(
        "basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\n"
        "extendedKeyUsage=serverAuth\nsubjectAltName=IP:127.0.0.1\n", encoding="ascii")

    def call(*args):
        subprocess.run([openssl, *args], cwd=folder, check=True, timeout=60,
                       stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)

    key = ("-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256", "-nodes")
    call("req", "-new", "-x509", *key, "-keyout", "root.key", "-days", "2", "-out", "root.pem",
         "-subj", "/CN=XRT loopback fixture", "-addext", "basicConstraints=critical,CA:TRUE",
         "-addext", "keyUsage=critical,keyCertSign,cRLSign")
    call("req", "-new", *key, "-keyout", "server.key", "-out", "server.csr", "-subj", "/CN=127.0.0.1")
    call("x509", "-req", "-in", "server.csr", "-CA", "root.pem", "-CAkey", "root.key", "-set_serial", "2",
         "-days", "2", "-out", "server.pem", "-extfile", "leaf.cnf")


def prepare_windows(xl, work):
    """Install the fixture verifier only in a separate copy of the Windows SDK."""
    from check_xrt_examples import stage_toolchain

    tools = work / "sdk"
    stage_toolchain(xl, tools)
    for name in ("xhttp", "xhttp-policy", "xhttp-client", "volc.core"):
        shutil.copytree(xl.parent / "extlibs" / name, tools / "extlibs" / name)
    client = tools / "extlibs/volc.core/x_volc_core_native.c"
    manifest = client.parent / "xlang.package.json"
    metadata = json.loads(manifest.read_bytes())
    metadata["artifact"]["xrtModules"].append("XRT_MODULE_X509_STORE_FILE")
    manifest.write_text(json.dumps(metadata, indent=4) + "\n", encoding="utf8", newline="\n")
    code = client.read_text(encoding="utf8")
    include = "#include <xlang_xhttp_client.h>"
    call = "client = xrtHttpClientCreate(engine, &client_cfg);"
    if code.count(include) != 1 or code.count(call) != 1:
        raise ValueError("unexpected Volc client source")
    code = code.replace(include, include + '\n#include "volc_test_client.h"')
    code = code.replace(call, "client = fixtureHttpClient(engine, &client_cfg);")
    client.write_text(code, encoding="utf8", newline="\n")
    shutil.copy2(ROOT / "test/xrt/volc_test_client.h", client.parent)
    return tools / xl.name


def verify(xl, trust, out, timeout, repeats):
    out.mkdir(parents=True, exist_ok=False)
    if os.name == "nt":
        xl = prepare_windows(xl, out)
    source = ROOT / "test/xrt/volc_transport.xl"
    env = dict(os.environ)
    for key in ("XLANG_SDK_ROOT", "XLANG_PACKAGE_PATH"):
        env.pop(key, None)
    packages = xl.parent / "extlibs"
    names = ("volc.core", "xhttp-client", "xhttp-policy", "xhttp")
    native = packages / "volc.core/x_volc_core_native.c"
    binding = packages / "volc.core/src/volc_core.xl"

    def build(work, *, dynamic=False):
        binary = work / ("request.exe" if os.name == "nt" else "request")
        report = work / "inputs.json"
        flags = ["--native-linkage", "dynamic"] if dynamic else []
        subprocess.run([xl, "build", source, *flags, "--input-report", report, "-o", binary],
                       cwd=work, env=env, check=True, timeout=timeout)
        data = json.loads(report.read_bytes())
        if not data["complete"] or data.get("XLANG_PACKAGE_PATH"):
            raise ValueError("expected complete inputs without a package override")
        files = {Path(row["path"]).resolve(): row.get("sha256", "").lower() for row in data["files"]}
        selected, providers = selected_packages(packages, names, files, dynamic=dynamic)
        required = [source, native, binding]
        if providers:
            if set(providers) != set(names[1:]):
                raise ValueError("expected all three HTTP providers")
            required.extend(packages / name / "src/host_bootstrap.xl" for name in providers)
        for path in required:
            if files.get(path) != sha256(path):
                raise ValueError(f"stale or missing input: {path}")
        if dynamic:
            for name, expected in providers.items():
                package = packages / name
                data = json.loads((package / "xlang.package.json").read_bytes())
                image = member(package, data["links"][0].removeprefix("./"))
                shutil.copy2(image, work)
                if sha256(work / image.name) != expected:
                    raise ValueError(f"image changed: {name}")
        return binary, sha256(report), selected, providers

    binary, inputs, selected, archives = build(out)
    result = dict(compiler=sha256(xl), source=sha256(source), native=sha256(native),
                  inputs=inputs, binding=sha256(binding), binary=sha256(binary),
                  privateWindowsVerifier=os.name == "nt",
                  packages=selected, archives=archives)
    result["jit"] = exercise([xl, "run", source, "--"], trust, out, timeout)
    result["standalone"] = [exercise([binary], trust, out, timeout) for _ in range(repeats)]
    if archives:
        for mode in ("static", "dynamic"):
            result[mode + "Jit"] = exercise([xl, "run", source, "--native-linkage", mode, "--"],
                                             trust, out, timeout)
        work = out / "dynamic"
        work.mkdir()
        image, inputs, manifests, providers = build(work, dynamic=True)
        if manifests != selected or providers.keys() != archives.keys():
            raise ValueError("package selection changed between builds")
        result["dynamic"] = dict(inputs=inputs, binary=sha256(image), providers=providers,
                                 standalone=[exercise([image], trust, work, timeout, local_images=True)
                                             for _ in range(repeats)])
    (out / "report.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True, help="compiler beside the migrated packages")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--openssl", default="openssl")
    parser.add_argument("--timeout", type=int, default=240)
    parser.add_argument("--repeats", type=int, default=5)
    args = parser.parse_args()
    if args.repeats < 1 or args.timeout < 1:
        parser.error("timeouts and repeat counts must be positive")
    with TemporaryDirectory() as temp:
        trust = Path(temp)
        fixture(args.openssl, trust)
        result = verify(args.xl.resolve(), trust, args.out.resolve(), args.timeout, args.repeats)
    native = bool(result["archives"])
    print(f"Checked two HTTPS responses in {3 if native else 1} JIT modes "
          f"and {args.repeats * (2 if native else 1)} standalone runs")
