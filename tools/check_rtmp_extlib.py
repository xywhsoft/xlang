"""Verify the source package with MediaMTX, FFmpeg and scripted loopback RTMP sessions."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
import zipfile

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, download, sha, tree, verify


BINDING = ROOT / "lib/bindings/rtmp"
VERSION = "1.16.1"
FILENAME = f"mediamtx_v{VERSION}_windows_amd64.zip"
URL = f"https://github.com/bluenviron/mediamtx/releases/download/v{VERSION}/{FILENAME}"
SERVER_SHA = "d323902028c2c0062a0ae336132c38802d55319bc953ec04227dff470f8331cc"
FF_WHEEL = "imageio_ffmpeg-0.6.0-py3-none-win_amd64.whl"
FF_SHA = "02fa47c83703c37df6bfe4896aab339013f62bf02c5ebf2dce6da56af04ffc0a"
FF_URL = "https://files.pythonhosted.org/packages/2c/c6/fa760e12a2483469e2bf5058c5faff664acf66cadb4df2ad6205b016a73d/" + FF_WHEEL

CONFIG = """logLevel: info
logDestinations: [stdout]
api: no
metrics: no
playback: no
pprof: no
rtsp: no
hls: no
webrtc: no
srt: no
rtmp: yes
rtmpAddress: 127.0.0.1:{port}
rtmpEncryption: optional
rtmpsAddress: 127.0.0.1:{tls_port}
rtmpServerKey: leaf.key
rtmpServerCert: leaf.pem
readTimeout: 60s
writeTimeout: 60s
paths:
  all_others:
"""


@contextmanager
def process(args, path, env=None):
    with path.open("wb") as log:
        with subprocess.Popen(args, cwd=path.parent, stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                              env=env, creationflags=subprocess.CREATE_NO_WINDOW) as proc:
            try:
                yield proc
            finally:
                if proc.poll() is None:
                    proc.terminate()
                    try:
                        proc.wait(timeout=10)
                    except subprocess.TimeoutExpired:
                        proc.kill()


def wait_log(proc, path, text):
    deadline = time.monotonic() + 90
    while text not in path.read_text("utf-8", errors="replace"):
        if time.monotonic() >= deadline or proc.poll() is not None:
            raise RuntimeError(f"Missing {text} in {path}")
        time.sleep(0.1)


@contextmanager
def server(work, exe):
    with socket.socket() as sock, socket.socket() as secure:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
        secure.bind(("127.0.0.1", 0))
        tls_port = secure.getsockname()[1]
    cfg = work / "mediamtx.yml"
    cfg.write_text(CONFIG.format(port=port, tls_port=tls_port), "ascii")
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("MTX_", "RTSP_"))}
    env["GOMAXPROCS"] = "2"
    log = work / "media.log"
    with process([exe, cfg], log, env) as proc:
        wait_log(proc, log, "listener opened")
        wait_log(proc, log, "[RTMPS] listener opened")
        yield port, tls_port, proc, log


def pattern(work, ffmpeg):
    path = work / "source.flv"
    args = [ffmpeg, "-nostdin", "-v", "error", "-f", "lavfi", "-i", "smptebars=size=640x480:rate=10",
            "-frames:v", "20", "-an", "-c:v", "libx264", "-threads", "1", "-preset", "ultrafast", "-tune",
            "zerolatency", "-qp", "0", "-g", "1", "-pix_fmt", "yuv420p", "-f", "flv", path]
    subprocess.run(args, cwd=work, check=True, timeout=90)
    return path


def build(work):
    package = work / "extlibs/rtmp"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


def programs(work, fetch):
    cache = work.parent / "downloads"
    download(cache / FILENAME, URL, SERVER_SHA, fetch)
    download(cache / FF_WHEEL, FF_URL, FF_SHA, fetch)
    mtx, ff = work / "mediamtx.exe", work / "ffmpeg.exe"
    with zipfile.ZipFile(cache / FILENAME) as archive:
        mtx.write_bytes(archive.read("mediamtx.exe"))
    with zipfile.ZipFile(cache / FF_WHEEL) as archive:
        ff.write_bytes(archive.read("imageio_ffmpeg/binaries/ffmpeg-win-x86_64-v7.1.exe"))
    return mtx, ff


def identity(home, openssl):
    def invoke(*args):
        subprocess.run([openssl, *args], cwd=home, check=True, stdout=subprocess.DEVNULL, timeout=30)

    for name in ("root","leaf"):
        invoke("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", name + ".key")
    invoke("req", "-new", "-x509", "-sha256", "-days", "2", "-key", "root.key",
           "-subj", "/CN=XL fixture root", "-out", "root.pem",
           "-addext", "basicConstraints=critical,CA:TRUE", "-addext", "keyUsage=critical,keyCertSign,cRLSign")
    invoke("req", "-new", "-sha256", "-key", "leaf.key", "-subj", "/CN=127.0.0.1", "-out", "leaf.csr")
    (home / "ext.conf").write_text("subjectAltName=IP:127.0.0.1\nbasicConstraints=critical,CA:FALSE\n"
                                    "keyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\n", "ascii")
    invoke("x509", "-req", "-in", "leaf.csr", "-CA", "root.pem", "-CAkey", "root.key",
           "-CAcreateserial", "-days", "2", "-sha256", "-extfile", "ext.conf", "-out", "leaf.pem")
    invoke("x509", "-in", "root.pem", "-outform", "DER", "-out", "root.der")


def decode(ff, input_url, count):
    args = [ff, "-nostdin", "-v", "error", "-analyzeduration", "500000", "-probesize", "32768", "-i",
            input_url, "-frames:v", str(count), "-pix_fmt", "yuv420p", "-threads", "1", "-f", "rawvideo", "-"]
    data = subprocess.run(args, stdout=subprocess.PIPE, check=True, timeout=60).stdout
    if len(data) != 640 * 480 * 3 // 2 * count:
        raise ValueError("Missing decoded video frames")
    return data


def observe(srv, log, ff, url, name, frame):
    wait_log(srv, log, f"is publishing to path 'live/{name}'")
    if decode(ff, url + name, 6) != frame * 6:
        raise ValueError("Captured stream differs from original color bars")
    return 6


def number(value):
    return b"\0" + struct.pack(">d", value)


def text(value):
    return b"\x02" + len(value).to_bytes(2, "big") + value


def packet(kind, data, stream=0, csid=2):
    if len(data) > 128:
        raise ValueError("Fixture message requires fragmentation")
    return bytes([csid, 0, 0, 0]) + len(data).to_bytes(3, "big") + bytes([kind]) + stream.to_bytes(4, "little") + data


def status(name, code, stream=0):
    body = text(name) + number(0 if stream else 1) + b"\x05\x03\0\x04code" + text(code) + b"\0\0\x09"
    return packet(20, body, stream, 3)


def take(sock, n):
    data = bytearray()
    while len(data) < n:
        block = sock.recv(n - len(data))
        if not block:
            raise EOFError(f"Expected {n} bytes")
        data.extend(block)
    return bytes(data)


def message(sock, kind):
    header = take(sock, 12)
    if header[0] >= 64 or header[7] != kind:
        raise ValueError(f"Unexpected header {header!r}")
    if header[1:4] == b"\xff" * 3 and take(sock, 4) != b"\x01\0\0\0":
        raise ValueError("Unexpected extended timestamp")
    return take(sock, int.from_bytes(header[4:7], "big"))


def scripted_reply(sock, scenario):
    sock.settimeout(30)
    c1 = take(sock, 1537)
    if scenario == "version":
        sock.sendall(b"\x02")
        return
    s1 = b"\0" * 8 + b"x" * 1528
    sock.sendall(b"\x03" + s1)
    if take(sock, 1536)[8:] != s1[8:]:
        raise ValueError("Bad handshake response")
    sock.sendall(c1[1:] if scenario != "echo" else s1)
    if scenario == "echo":
        return
    if message(sock, 1) != b"\0\0\x04\0" or not message(sock, 20).startswith(text(b"connect")):
        raise ValueError("Expected chunk size and connect")
    if scenario == "refused":
        sock.sendall(status(b"_error", b"NetConnection.Connect.Rejected"))
        return
    if scenario == "chunk":
        sock.sendall(b"\xc3")
        return
    if scenario == "command":
        sock.sendall(packet(20, text(b"_result") + number(1) + b"\x03\x00\x02a", 0, 3))
        return
    sock.sendall(status(b"_result", b"NetConnection.Connect.Success"))
    if not message(sock, 20).startswith(text(b"createStream")):
        raise ValueError("Expected createStream")
    sock.sendall(packet(20, text(b"_result") + number(2) + b"\x05" + number(1), 0, 3))
    publisher = scenario == "control"
    if not message(sock, 20).startswith(text(b"publish" if publisher else b"play")):
        raise ValueError("Unexpected stream action")
    ping = packet(4, b"\0\x06ping")
    if publisher:
        sock.sendall(status(b"onStatus", b"NetStream.Publish.Start", 1) + ping)
        if message(sock, 4) != b"\0\x07ping" or message(sock, 9) != b"abcde":
            raise ValueError("Expected publisher pong and media")
        return

    # CSID 6 uses extended timestamps. CSID 70 finishes between two video chunks.
    sock.sendall(status(b"onStatus", b"NetStream.Play.Start", 1) + ping +
                 packet(5, b"\0\0\0\x40") + packet(1, b"\0\0\0\x03") +
                 bytes.fromhex("06 ffffff 000005 09 01000000 01000000") + b"abc" +
                 bytes.fromhex("00 06 000005 000002 08 01000000") + b"aa" +
                 bytes.fromhex("c6 01000000") + b"de" +
                 bytes.fromhex("46 000007 000002 09") + b"fg" +
                 bytes.fromhex("86 000009") + b"hi\xc6jk" +
                 bytes.fromhex("02 000000 000004 01 00000000 000000 c2 00"))
    if message(sock, 4) != b"\0\x07ping" or int.from_bytes(message(sock, 3), "big") < 64:
        raise ValueError("Expected player pong and acknowledgement")


def serve_replies(listener):
    for scenario in ("script", "version", "echo", "refused", "chunk", "command", "control"):
        with listener.accept()[0] as sock:
            scripted_reply(sock, scenario)
    return 7


def exercise(work, package, args):
    mtx, ff = programs(work, args.fetch)
    src = pattern(work, ff)
    frame = decode(ff, src, 1)
    captured, observed, scripted = {}, {}, {}

    def prepare(case, source):
        if source.name == "inspect.xl":
            return [str(src)]

        def arguments(mode):
            if source.name == "play.xl":
                captured[mode] = case / (mode + ".flv")
                return [str(tls_port), str(captured[mode]), str(home / "root.der")]
            if source.name == "publish.xl":
                name = "out" + mode
                observed[mode] = pool.submit(observe, srv, log, ff, url, name, frame)
                return [str(port), str(src), name]
            if source.name == "responses.xl":
                if "jit" in scripted:
                    scripted["jit"].result(timeout=40)
                scripted[mode] = pool.submit(serve_replies, listener)
                return [str(listener.getsockname()[1])]
            return []
        return arguments

    with tempfile.TemporaryDirectory(prefix="media-", dir=work) as folder:
        home = Path(folder)
        identity(home, args.openssl.resolve())
        with ThreadPoolExecutor(3) as pool, socket.socket() as listener, server(home, mtx) as (port, tls_port, srv, log):
            listener.bind(("127.0.0.1", 0))
            listener.listen()
            listener.settimeout(120)
            url = f"rtmp://127.0.0.1:{port}/live/"
            publish = [ff, "-nostdin", "-v", "error", "-re", "-stream_loop", "-1", "-i", src, "-c", "copy",
                       "-f", "flv", url + "input"]
            with process(publish, home / "writer.log") as sender:
                wait_log(sender, log, "is publishing to path 'live/input'")
                tests = verify(package, None, work, prepare=prepare)
                for mode in ("jit", "aot"):
                    if decode(ff, captured[mode], 10) != frame * 10:
                        raise ValueError("RTMPS capture differs from source")
                    if observed[mode].result(timeout=60) != 6 or scripted[mode].result(timeout=60) != 7:
                        raise ValueError("Missing RTMP cases")
    return tests, {"mediaMTX": VERSION, "mediaMTXSha256": SERVER_SHA, "ffmpeg": "7.1",
                   "wheelSha256": FF_SHA, "frameSha256": hashlib.sha256(frame).hexdigest(),
                   "perMode": {"playedFrames": 10, "publishedFramesReadBack": 6, "scriptedSessions": 7}}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    parser.add_argument("--openssl", type=Path, default=Path("C:/Program Files/Git/usr/bin/openssl.exe"))
    args = parser.parse_args()
    if not args.openssl.is_file():
        parser.error("Provide --openssl for temporary fixture certificates")
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Choose an external work directory and Python 3.12+")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the pinned RTMP fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"rtmp-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_rtmp_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "rtmp", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "MediaMTX loopback with temporary TLS identity, FFmpeg H.264 color bars",
                   "RTMP publish and RTMPS play, independent raw video comparison in both directions",
                   "FLV sizes and timestamps, chunk formats 0-3, interleaved messages, ping and acknowledgement",
                   "wrong handshake, refusal, invalid chunks and truncated AMF"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"rtmp-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical archives built in separate directories")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or bindings changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
