"""Run MinIO S3 checks against fresh loopback servers, including a local TLS CA."""
import argparse
from contextlib import contextmanager
from datetime import datetime, timedelta, timezone
import hashlib
import hmac
from http.server import BaseHTTPRequestHandler, HTTPServer
import ipaddress
import json
import os
from pathlib import Path
import platform
import secrets
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET

import cryptography
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec

from check_ml_extlibs import (PLATFORM, ROOT, WINDOWS, XL, archive_package, compiler_identity, sha, tree, verify)


BINDING = ROOT / "lib/bindings/minio"
VERSION = "RELEASE.2025-09-07T16-13-09Z"
FILENAME = f"minio.windows-amd64.{VERSION}.exe"
URL = f"https://github.com/minio/minio/releases/download/{VERSION}/{FILENAME}"
DIGEST = "af709e6ba68488404e85acdd22a3030d0f5e56a108d4b27d744f18ceb50861b4"
HOST = "127.0.0.1"
ACCESS = "xlangfixture"


def build(work):
    package = work / "extlibs/minio"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def download(path, fetch):
    if fetch and not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(URL, timeout=180) as response:
            payload = response.read(160 * 1024 * 1024)
        if hashlib.sha256(payload).hexdigest() != DIGEST:
            raise ValueError(f"Unexpected download from {URL}")
        with path.open("xb") as file:
            file.write(payload)
    if not path.is_file() or sha(path) != DIGEST:
        raise ValueError(f"Need {path} with SHA-256 {DIGEST} from {URL}")


def identity(folder):
    now = datetime.now(timezone.utc)
    ca_key = ec.generate_private_key(ec.SECP256R1())
    key = ec.generate_private_key(ec.SECP256R1())
    issuer = x509.Name([x509.NameAttribute(x509.oid.NameOID.COMMON_NAME, "XL local MinIO fixture")])
    name = x509.Name([x509.NameAttribute(x509.oid.NameOID.COMMON_NAME, "localhost")])

    def certificate(subject, public, is_ca):
        builder = (x509.CertificateBuilder().subject_name(subject).issuer_name(issuer).public_key(public)
                   .serial_number(x509.random_serial_number()).not_valid_before(now - timedelta(days=1))
                   .not_valid_after(now + timedelta(days=1))
                   .add_extension(x509.BasicConstraints(ca=is_ca, path_length=None), True)
                   .add_extension(x509.KeyUsage(not is_ca, False, False, False, False, is_ca, is_ca, False, False), True))
        if not is_ca:
            names = [x509.DNSName("localhost"), x509.IPAddress(ipaddress.ip_address(HOST))]
            builder = (builder.add_extension(x509.SubjectAlternativeName(names), False)
                       .add_extension(x509.ExtendedKeyUsage([x509.oid.ExtendedKeyUsageOID.SERVER_AUTH]), False))
        return builder.sign(ca_key, hashes.SHA256())

    ca = certificate(issuer, ca_key.public_key(), True)
    leaf = certificate(name, key.public_key(), False)
    pem = serialization.Encoding.PEM
    (folder / "root.der").write_bytes(ca.public_bytes(serialization.Encoding.DER))
    (folder / "public.crt").write_bytes(leaf.public_bytes(pem))
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.load_verify_locations(cadata=ca.public_bytes(pem).decode("ascii"))
    (folder / "private.key").write_bytes(key.private_bytes(pem, serialization.PrivateFormat.PKCS8,
                                                           serialization.NoEncryption()))
    return context


@contextmanager
def server(work, exe, secure):
    with socket.socket() as sock:
        sock.bind((HOST, 0))
        port = sock.getsockname()[1]
    folder = work / ("tls" if secure else "http")
    folder.mkdir()
    certs = folder / "certs"
    certs.mkdir()
    secret = secrets.token_hex(24)
    endpoint = f"{HOST}:{port}"
    args = [exe, "server", "--quiet", "--address", endpoint, "--certs-dir", certs, folder / "data"]
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("MINIO", "AWS_"))}
    env.update(HOME=str(folder), USERPROFILE=str(folder), GOMAXPROCS="2", MINIO_BROWSER="off",
               MINIO_ROOT_USER=ACCESS, MINIO_ROOT_PASSWORD=secret, MINIO_UPDATE="off")
    try:
        handlers = [urllib.request.ProxyHandler({})]
        if secure:
            handlers.append(urllib.request.HTTPSHandler(context=identity(certs)))
        opener = urllib.request.build_opener(*handlers)
        url = ("https://" if secure else "http://") + endpoint
        with (folder / "server.log").open("wb") as log:
            with subprocess.Popen(args, cwd=folder, env=env, stdout=log, stderr=log) as proc:
                try:
                    deadline = time.monotonic() + 100
                    while True:
                        if proc.poll() is not None or time.monotonic() > deadline:
                            raise RuntimeError(f"MinIO startup failed, see {log.name}")
                        try:
                            with opener.open(url + "/minio/health/ready", timeout=4) as response:
                                if response.status == 200 and (folder / "data/.minio.sys").is_dir():
                                    break
                        except OSError:
                            pass
                        time.sleep(0.2)
                    path = folder / "fixture.key"
                    path.write_text(secret, encoding="ascii")
                    yield port, path, certs / "root.der", opener, url
                finally:
                    if proc.poll() is None:
                        proc.terminate()
                        try:
                            proc.wait(timeout=8)
                        except subprocess.TimeoutExpired:
                            proc.kill()
    finally:
        (certs / "private.key").unlink(missing_ok=True)
        (folder / "fixture.key").unlink(missing_ok=True)


def request(opener, url, path, secret, method="GET", payload=b"", query=""):
    # Use only Python's standard library for the independent S3 reads and writes.
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    region = "us-east-1"
    scope = stamp[:8] + "/" + region + "/s3/aws4_request"
    uri = urllib.parse.quote(path)
    headers = {"host": urllib.parse.urlsplit(url).netloc, "x-amz-date": stamp,
               "x-amz-content-sha256": hashlib.sha256(payload).hexdigest()}
    names = ";".join(sorted(headers))
    fields = "".join(f"{name}:{headers[name]}\n" for name in sorted(headers))
    text = "\n".join([method, uri, query, fields, names, headers["x-amz-content-sha256"]])
    message = f"AWS4-HMAC-SHA256\n{stamp}\n{scope}\n" + hashlib.sha256(text.encode()).hexdigest()
    key = ("AWS4" + secret).encode()
    for part in scope.split("/"):
        key = hmac.digest(key, part.encode(), "sha256")
    signature = hmac.digest(key, message.encode(), "sha256").hex()
    headers["Authorization"] = (f"AWS4-HMAC-SHA256 Credential={ACCESS}/{scope}, SignedHeaders={names}, "
                                f"Signature={signature}")
    target = url + uri + ("?" + query if query else "")
    req = urllib.request.Request(target, payload if method == "PUT" else None, headers, method=method)
    with opener.open(req, timeout=12) as response:
        return response.read()


def read_back(opener, url, key, mode):
    secret = key.read_text(encoding="ascii")
    bucket = "/xlang-" + mode
    expected = {"目录/a +#&%文.bin": b"\x00abc\xffxyz", "elsewhere": b"keep"}
    page = ET.fromstring(request(opener, url, bucket, secret, query="list-type=2"))
    rows = sorted((node.findtext("{*}Key"), int(node.findtext("{*}Size"))) for node in page.findall("{*}Contents"))
    if rows != sorted((name, len(data)) for name, data in expected.items()):
        raise ValueError(f"Unexpected bucket contents: {rows!r}")
    for name, data in expected.items():
        if request(opener, url, bucket + "/" + name, secret) != data:
            raise ValueError("Python did not retrieve the expected object")
    return len(rows)


FAULTS = ["lost", "truncated", "denied", "redirect", "wrong", "malformed", "size", "loop", "ok%3F"]


class BadResponse(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_PUT(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path == "/items/lost" and body == b"abc":
            self.server.seen.append("lost")
        self.close_connection = True

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path)
        name = path.path.rsplit("/", 1)[1]
        raw = b"ok"
        if self.path.startswith("/items?"):
            name = urllib.parse.parse_qs(path.query)["prefix"][0]
            raw = b"<ListBucketResult>"
            if name != "malformed":
                more = ("<IsTruncated>true</IsTruncated><NextContinuationToken>same</NextContinuationToken>"
                        if name == "loop" else "<IsTruncated>false</IsTruncated>")
                raw = (f"<ListBucketResult><Name>items</Name><EncodingType>url</EncodingType>{more}"
                       f"<KeyCount>1</KeyCount><Contents><Key>{name}</Key><Size>-1</Size><LastModified>today</LastModified>"
                       "<ETag>test</ETag></Contents></ListBucketResult>").encode()
        self.server.seen.append(name)
        self.send_response({"wrong": 206, "denied": 403, "redirect": 307}.get(name, 200))
        if name == "wrong":
            self.send_header("Content-Range", "bytes 0-1/12")
        if name == "redirect":
            self.send_header("Location", "/items/ok%3F")
        self.send_header("Content-Length", str(len(raw) + (name == "truncated")))
        self.end_headers()
        self.wfile.write(raw)


@contextmanager
def faults():
    with HTTPServer(("127.0.0.1", 0), BadResponse) as peer:
        peer.seen = []
        worker = threading.Thread(target=peer.serve_forever, args=(0.05,))
        worker.start()
        try:
            yield peer
        finally:
            peer.shutdown()
            worker.join()


def exercise(work, package, fetch):
    exe = work.parent / "downloads" / FILENAME
    download(exe, fetch)
    payload = work / "large.bin"
    payload.write_bytes(bytes(range(256)) * 8193)
    runs = []

    def prepare(case, source):
        if source.name == "fingerprint.xl":
            return [ACCESS, str(http_key), str(http_port), "readme", "读取 +.bin"]
        if source.name == "responses.xl":
            return [str(peer.server_address[1])]
        if source.name == "service.xl":
            def arguments(mode):
                runs.append(mode)
                return [mode, str(payload), str(http_port), str(http_key), str(tls_port), str(tls_key), str(root)]
            return arguments
        return []

    with server(work, exe, False) as plain, server(work, exe, True) as secure, faults() as peer:
        http_port, http_key, _, opener, url = plain
        tls_port, tls_key, root, _, _ = secure
        seed = http_key.read_text(encoding="ascii")
        request(opener, url, "/readme", seed, "PUT")
        request(opener, url, "/readme/读取 +.bin", seed, "PUT", b"Python to xlang\x00\xff")
        tests = verify(package, None, work, prepare=prepare)
        counts = {scheme: sum(read_back(endpoint[3], endpoint[4], endpoint[1], mode) for mode in runs)
                  for scheme, endpoint in [("http", plain), ("https", secure)]}
    if peer.seen != FAULTS * 2 or runs != ["jit", "aot"] or counts != {"http": 4, "https": 4}:
        raise RuntimeError("Missing operations or unexpected retries")
    return tests, {"version": VERSION, "url": URL, "sha256": DIGEST, "cryptography": cryptography.__version__,
                   "readBackObjects": counts, "roundTripBytes": payload.stat().st_size, "roundTripSha256": sha(payload),
                   "scriptedRequestsPerMode": FAULTS}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the pinned MinIO fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"minio-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_minio_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    dependency = XL.parent / "extlibs/xml.etree"
    xml = tree(dependency)
    if not xml or json.loads((dependency / "xlang.package.json").read_text(encoding="utf-8-sig"))["version"] != "1.0.0":
        raise ValueError("Need xml.etree 1.0.0")
    archive, package = build(work)
    tests, reference = exercise(work, package, args.fetch)
    report = {
        "name": "minio", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "dependencies": {"xml.etree": xml},
        "checks": ["check", "JIT", "AOT", "isolated MinIO HTTP and HTTPS servers, per-run CA and credentials",
                   "Python SigV4 upload, independent list and readback, binary round trips, HEAD and byte ranges",
                   "bucket lifecycle, overwrite, URL-encoded keys, prefix pagination, missing and empty objects",
                   "invalid XML, sizes, range and token, redirects, truncated body and lost PUT without retry"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"minio-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if tree(dependency) != xml:
        raise RuntimeError("xml.etree changed during verification")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or bindings changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
