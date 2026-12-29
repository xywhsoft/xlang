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

from check_ml_extlibs import (EXPECTED, PLATFORM, ROOT, WINDOWS, XL, archive_package, compiler_identity, sha, tree, verify)


BINDING = ROOT / "lib/bindings/minio"
VERSION = "RELEASE.2025-09-07T16-13-09Z"
FILENAME = f"minio.windows-amd64.{VERSION}.exe"
URL = f"https://github.com/minio/minio/releases/download/{VERSION}/{FILENAME}"
DIGEST = "af709e6ba68488404e85acdd22a3030d0f5e56a108d4b27d744f18ceb50861b4"
LINUX_FILENAME = f"minio.linux-amd64.{VERSION}"
LINUX_URL = f"https://github.com/minio/minio/releases/download/{VERSION}/{LINUX_FILENAME}"
LINUX_DIGEST = "7c5bd8512c6e966455b1d198209358b2d191c77a83ab377c4073281065fb855f"
HOST = "127.0.0.1"
ACCESS = "xlangfixture"


def build(work):
    package = work / "extlibs/minio"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def download(path, fetch, url, digest):
    if fetch and not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(url, timeout=180) as response:
            payload = response.read(160 * 1024 * 1024)
        if hashlib.sha256(payload).hexdigest() != digest:
            raise ValueError(f"Unexpected download from {url}")
        with path.open("xb") as file:
            file.write(payload)
    if not path.is_file() or sha(path) != digest:
        raise ValueError(f"Need {path} with SHA-256 {digest} from {url}")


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
def local_process(folder, exe, secret):
    with socket.socket() as sock:
        sock.bind((HOST, 0))
        port = sock.getsockname()[1]
    args = [exe, "server", "--quiet", "--address", f"{HOST}:{port}", "--certs-dir", folder / "certs", folder / "data"]
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("MINIO", "AWS_"))}
    env.update(HOME=str(folder), USERPROFILE=str(folder), GOMAXPROCS="2", MINIO_BROWSER="off",
               MINIO_ROOT_USER=ACCESS, MINIO_ROOT_PASSWORD=secret, MINIO_UPDATE="off")
    with (folder / "server.log").open("wb") as log:
        with subprocess.Popen(args, cwd=folder, env=env, stdout=log, stderr=log) as proc:
            try:
                yield proc, port
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=8)
                    except subprocess.TimeoutExpired:
                        proc.kill()


@contextmanager
def linux_process(folder, exe, secret, qemu):
    from core_linux_guest import SETUP, initrd, start

    script = SETUP + f"""mkdir -p /data /certs
mount -t tmpfs -o size=1024m tmpfs /data
if [ -f /private.key ]; then mv /private.key /public.crt /certs/; fi
export HOME=/tmp GOMAXPROCS=2 MINIO_BROWSER=off MINIO_ROOT_USER={ACCESS} MINIO_UPDATE=off
export MINIO_ROOT_PASSWORD=$(cat /fixture.key)
exec /minio server --quiet --address :9000 --certs-dir /certs /data
"""
    files = {"minio": exe.read_bytes(), "test-init": script.encode("ascii"), "fixture.key": secret.encode("ascii")}
    for name in ("private.key", "public.crt"):
        path = folder / "certs" / name
        if path.is_file():
            files[name] = path.read_bytes()
    try:
        initrd(folder, files, folder.parent)
        with start(folder, qemu, folder.parent, 9000, ram=2048) as pair:
            yield pair
    finally:
        (folder / "guest.img").unlink(missing_ok=True)


@contextmanager
def server(work, exe, secure, qemu=None):
    folder = work / ("tls" if secure else "http")
    folder.mkdir()
    certs = folder / "certs"
    certs.mkdir()
    secret = secrets.token_hex(24)
    try:
        handlers = [urllib.request.ProxyHandler({})]
        if secure:
            handlers.append(urllib.request.HTTPSHandler(context=identity(certs)))
        opener = urllib.request.build_opener(*handlers)
        service = linux_process(folder, exe, secret, qemu) if qemu else local_process(folder, exe, secret)
        with service as (proc, port):
            url = ("https://" if secure else "http://") + f"{HOST}:{port}"
            deadline = time.monotonic() + 420
            while True:
                if proc.poll() is not None or time.monotonic() > deadline:
                    raise RuntimeError(f"MinIO startup failed, see logs in {folder}")
                try:
                    with opener.open(url + "/minio/health/ready", timeout=4) as response:
                        if response.status == 200 and (qemu or (folder / "data/.minio.sys").is_dir()):
                            break
                except OSError:
                    pass
                time.sleep(0.2)
            path = folder / "fixture.key"
            path.write_text(secret, encoding="ascii")
            yield port, path, certs / "root.der", opener, url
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


def check_multipart(opener, url, key, mode, source):
    secret = key.read_text(encoding="ascii")
    bucket = "/parts-" + mode
    expected = {"目录/试 +&%文.bin": source.read_bytes(), "binary": b"\x00one\xff", "empty": b""}
    page = ET.fromstring(request(opener, url, bucket, secret, query="list-type=2"))
    rows = {n.findtext("{*}Key"): int(n.findtext("{*}Size")) for n in page.findall("{*}Contents")}
    if rows != {k: len(v) for k, v in expected.items()}:
        raise ValueError("Unexpected multipart object names or lengths")
    for name, data in expected.items():
        if request(opener, url, bucket + "/" + name, secret) != data:
            raise ValueError("Multipart object content mismatch")
    uploads = ET.fromstring(request(opener, url, bucket, secret, query="uploads="))
    if not uploads.tag.endswith("ListMultipartUploadsResult") or uploads.findall("{*}Upload"):
        raise ValueError("Incomplete uploads remain")
    return len(expected)


FAULTS = ["lost", "truncated", "denied", "redirect", "wrong", "malformed", "size", "loop",
          "start-duplicate", "start-mismatch", "start-oversize", "start-long", "no-tag", "complete-embedded", "complete-done",
          "start-cleanup", "part-cleanup", "abort-cleanup", "ok%3F"]


DOWNLOADS = ["head-limit", "head-weak", "head-wildcard", "head-multiple"]
for scenario in ("precondition", "changed", "short", "wrong-size", "no-tag", "disconnect", "complete"):
    DOWNLOADS.extend([f"head-{scenario}", f"{scenario}-0", f"{scenario}-3"])
DOWNLOADS.append("complete-6")


class BadResponse(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def respond(self, status, data=b""):
        self.send_response(status)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        raw = self.rfile.read(int(self.headers["Content-Length"]))
        path = urllib.parse.urlsplit(self.path)
        key = path.path.rsplit("/", 1)[1]
        if key in ("duplicate", "mismatch", "oversize", "long", "cleanup") and path.query == "uploads=" and not raw:
            self.server.seen.append("start-" + key)
            fields = "<UploadId>a+/=&amp;</UploadId>"
            if key in ("oversize", "long"):
                fields = "<UploadId>" + "a" * (4096 + (key == "oversize")) + "</UploadId>"
            if key == "duplicate":
                fields *= 2
            if key == "mismatch":
                key = "other"
            self.respond(200, (f"<InitiateMultipartUploadResult><Bucket>items</Bucket><Key>{key}</Key>"
                               f"{fields}</InitiateMultipartUploadResult>").encode())
            return
        if key in ("embedded", "done") and path.query == "uploadId=a%2B%2F%3D%26":
            root = ET.fromstring(raw)
            parts = [(n.findtext("PartNumber"), n.findtext("ETag")) for n in root.findall("Part")]
            if root.tag == "CompleteMultipartUpload" and parts == [("1", '"a&b"'), ("2", '"<c>"')]:
                self.server.seen.append("complete-" + key)
                if key == "embedded":
                    self.respond(200, b" \r\n<Error><Code>InternalError</Code></Error>")
                else:
                    self.respond(200, b"\r\n <CompleteMultipartUploadResult><Bucket>items</Bucket><Key>done</Key>"
                                      b"<ETag>&quot;success&quot;</ETag></CompleteMultipartUploadResult>")
                return
        self.respond(400)

    def do_DELETE(self):
        if self.path == "/items/cleanup?uploadId=a%2B%2F%3D%26":
            self.server.seen.append("abort-cleanup")
            # A failed abort must not replace the part failure.
            self.respond(503)
        else:
            self.respond(400)

    def do_PUT(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path == "/items/cleanup?partNumber=1&uploadId=a%2B%2F%3D%26" and len(body) == 5242880:
            self.server.seen.append("part-cleanup")
            self.respond(409)
            return
        if self.path == "/items/no-tag?partNumber=10000&uploadId=a%2B%2F%3D%26" and body == b"binary":
            self.server.seen.append("no-tag")
            self.respond(200)
            return
        if self.path == "/items/lost" and body == b"abc":
            self.server.seen.append("lost")
        self.close_connection = True

    def do_HEAD(self):
        key = self.path.rsplit("/", 1)[1]
        self.server.downloads.append("head-" + key)
        tag = {"weak": 'W/"v1"', "wildcard": "*", "multiple": '"v1","v2"'}.get(key, '"v1"')
        self.send_response(200)
        self.send_header("Content-Length", "7")
        self.send_header("Last-Modified", "Wed, 01 Jan 2025 00:00:00 GMT")
        self.send_header("ETag", tag)
        self.send_header("Content-Type", "application/octet-stream")
        self.end_headers()

    def download(self, key):
        bounds = {"bytes=0-2": (0, 2), "bytes=3-5": (3, 5), "bytes=6-6": (6, 6)}
        interval = self.headers.get("Range")
        if (self.headers.get("If-Match") != '"v1"' or interval not in bounds
                or "host;if-match;range;" not in self.headers.get("Authorization", "")):
            self.respond(400)
            return
        lo, hi = bounds[interval]
        self.server.downloads.append(f"{key}-{lo}")
        if lo and key == "precondition":
            self.respond(412)
            return
        data = b"\x00\xffabc\x00d"[lo:hi + 1]
        if lo and key == "short":
            data = data[:-1]
            hi -= 1
        size = 8 if lo and key == "wrong-size" else 7
        self.send_response(206)
        self.send_header("Content-Range", f"bytes {lo}-{hi}/{size}")
        if not lo or key != "no-tag":
            self.send_header("ETag", '"v2"' if lo and key == "changed" else '"v1"')
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data[:-1] if lo and key == "disconnect" else data)

    def do_GET(self):
        if self.headers.get("If-Match") is not None:
            return self.download(self.path.rsplit("/", 1)[1])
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
        peer.downloads = []
        worker = threading.Thread(target=peer.serve_forever, args=(0.05,))
        worker.start()
        try:
            yield peer
        finally:
            peer.shutdown()
            worker.join()


def exercise(work, package, args):
    qemu = None
    if args.linux_server:
        from core_linux_guest import prepare_guest
        qemu, guest = prepare_guest(work, args.linux_server.resolve(), args.seven.resolve())
        filename, url, digest = LINUX_FILENAME, LINUX_URL, LINUX_DIGEST
    else:
        filename, url, digest = FILENAME, URL, DIGEST
    fixture = {"version": VERSION, "url": url, "sha256": digest, "cryptography": cryptography.__version__}
    if qemu:
        fixture["linuxGuest"] = guest
    exe = work.parent / "downloads" / filename
    download(exe, args.fetch, url, digest)
    payload = work / "large.bin"
    payload.write_bytes(bytes(range(256)) * 8193)
    source_file = work / "multipart.bin"
    # Each part has distinct bytes, so a duplicate or out-of-order part cannot match.
    with source_file.open("wb") as stream:
        for index, mib in enumerate((5, 5, 5, 2)):
            stream.write(bytes((i + index * 17) % 256 for i in range(256)) * (mib * 4096))
        stream.write(b"\x00\xffxyz")
    EXPECTED["minio"]["examples/upload.xl"] = f"{payload.stat().st_size}\n"
    runs = []
    multipart_runs = []
    downloads, examples, fault_outputs = {}, {}, {}
    example_body = b"Python to xlang\x00\xff"
    EXPECTED["minio"]["examples/download.xl"] = f"{len(example_body)}\n"

    def prepare(case, source):
        if source.name == "download.xl":
            def example(mode):
                examples[mode] = case / f"示例-{mode}.bin"
                return [ACCESS, str(http_key), str(http_port), "readme", "读取 +.bin", str(examples[mode])]
            return example
        if source.name == "download_errors.xl":
            def broken(mode):
                fault_outputs[mode] = case / f"keep-{mode}.bin"
                return [str(peer.server_address[1]), str(fault_outputs[mode])]
            return broken
        if source.name == "upload.xl":
            return [ACCESS, str(http_key), str(http_port), "readme", "file/medium.bin", str(payload)]
        if source.name == "fingerprint.xl":
            return [ACCESS, str(http_key), str(http_port), "readme", "读取 +.bin"]
        if source.name == "responses.xl":
            return [str(peer.server_address[1]), str(source_file)]
        if source.name == "multipart.xl":
            (case / "empty.bin").write_bytes(b"")

            def parts(mode):
                multipart_runs.append(mode)
                for scheme in ("http", "https"):
                    name = f"{mode}-{scheme}"
                    downloads[name] = case / f"{name}.bin"
                return [mode, str(source_file), str(http_port), str(http_key), str(tls_port), str(tls_key), str(root)]
            return parts
        if source.name == "service.xl":
            def arguments(mode):
                runs.append(mode)
                return [mode, str(payload), str(http_port), str(http_key), str(tls_port), str(tls_key), str(root)]
            return arguments
        return []

    with server(work, exe, False, qemu) as plain, server(work, exe, True, qemu) as secure, faults() as peer:
        http_port, http_key, _, opener, url = plain
        tls_port, tls_key, root, _, _ = secure
        seed = http_key.read_text(encoding="ascii")
        request(opener, url, "/readme", seed, "PUT")
        request(opener, url, "/readme/读取 +.bin", seed, "PUT", example_body)
        tests = verify(package, None, work, prepare=prepare)
        if request(opener, url, "/readme/file/medium.bin", seed) != payload.read_bytes():
            raise RuntimeError("Upload example content mismatch")
        counts = {scheme: sum(read_back(endpoint[3], endpoint[4], endpoint[1], mode) for mode in runs)
                  for scheme, endpoint in [("http", plain), ("https", secure)]}
        multi = {scheme: sum(check_multipart(endpoint[3], endpoint[4], endpoint[1], mode, source_file)
                             for mode in multipart_runs)
                 for scheme, endpoint in [("http", plain), ("https", secure)]}
    if set(examples) != {"jit", "aot"} or any(p.read_bytes() != example_body for p in examples.values()):
        raise RuntimeError("Downloaded example differs from independent source")
    if peer.downloads != DOWNLOADS * 2 or set(fault_outputs) != {"jit", "aot"}:
        raise RuntimeError(f"Unexpected conditional range requests: {peer.downloads}")
    if any(p.read_bytes() != b"\x00\xffabc\x00d" for p in fault_outputs.values()) or list(work.rglob("minio-*.tmp")):
        raise RuntimeError("Download not committed or temporary files left after failure")
    hashes = {name: sha(p) for name, p in downloads.items()}
    if len(hashes) != 4 or set(hashes.values()) != {sha(source_file)}:
        raise RuntimeError("Downloaded data differs from multipart input")
    if any(p.with_name(p.stem + "-empty.bin").read_bytes() for p in downloads.values()):
        raise RuntimeError("Expected empty download")
    if multipart_runs != ["jit", "aot"] or multi != {"http": 6, "https": 6}:
        raise RuntimeError("Missing multipart verification")
    if peer.seen != FAULTS * 2 or runs != ["jit", "aot"] or counts != {"http": 4, "https": 4}:
        raise RuntimeError("Missing operations or unexpected retries")
    return tests, {**fixture,
                   "readBackObjects": counts, "roundTripBytes": payload.stat().st_size, "roundTripSha256": sha(payload),
                   "multipart": {"readBackObjects": multi, "fileBytes": source_file.stat().st_size,
                                 "fileSha256": sha(source_file), "partBytes": 5242880, "parts": 4},
                   "downloads": {"files": hashes, "chunkBytes": 4194304, "exampleSha256": sha(examples["jit"]),
                                 "scriptedRequestsPerMode": DOWNLOADS},
                   "scriptedRequestsPerMode": FAULTS}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    parser.add_argument("--linux-server", type=Path, metavar="VM_ROOT",
                        help="Run pinned Linux MinIO in isolated guests using this directory's QEMU and Tiny Core ISO")
    parser.add_argument("--seven", type=Path, default=Path("C:/Program Files/7-Zip/7z.exe"))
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
    if args.linux_server:
        builders["core_linux_guest.py"] = sha(ROOT / "tools/core_linux_guest.py")
    dependency = XL.parent / "extlibs/xml.etree"
    xml = tree(dependency)
    if not xml or json.loads((dependency / "xlang.package.json").read_text(encoding="utf-8-sig"))["version"] != "1.0.0":
        raise ValueError("Need xml.etree 1.0.0")
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "minio", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "dependencies": {"xml.etree": xml},
        "checks": ["check", "JIT", "AOT", "isolated MinIO HTTP and HTTPS servers, per-run CA and credentials",
                   "Python SigV4 upload, independent list and readback, binary round trips, HEAD and byte ranges",
                   "bucket lifecycle, overwrite, URL-encoded keys, prefix pagination, missing and empty objects",
                   "multipart HTTP and TLS, range crossing part boundary, manual completion and abort, empty file",
                   "conditional range-to-file downloads, atomic publish, ETag and length drift, interrupted transfer",
                   "independent full readback, no pending uploads, embedded errors and failed cleanup",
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
