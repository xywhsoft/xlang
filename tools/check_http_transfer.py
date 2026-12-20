"""Run the compiled test/eco/transfer.xl against a local server with a forced disconnect."""
import argparse
import hashlib
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import subprocess
import tempfile
import threading
import time


BLOCK = bytes(range(256)) * 256
PREFIX = 3 * 1024 * 1024
TAG = '"xlang-test-1"'


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *_):
        pass

    def do_GET(self):
        state = self.server
        offset = 0 if not state.events else PREFIX
        expected = f"bytes={offset}-" if offset else None
        if (self.path != "/blob" or self.headers.get("Range") != expected
                or self.headers.get("If-Range") != (TAG if offset else None)):
            self.send_error(400)
            return
        self.send_response(206 if offset else 200)
        self.send_header("ETag", TAG)
        self.send_header("Content-Length", str(state.size - offset))
        if offset:
            self.send_header("Content-Range", f"bytes {offset}-{state.size - 1}/{state.size}")
        self.send_header("Connection", "close")
        self.end_headers()
        stop = state.size if offset else PREFIX
        for _ in range(offset, stop, len(BLOCK)):
            self.wfile.write(BLOCK)
        state.events.append(["GET", offset, stop])
        self.close_connection = True

    def do_PUT(self):
        state = self.server
        if self.path != "/blob" or self.headers.get("Transfer-Encoding", "").lower() != "chunked":
            self.send_error(400)
            return
        # Force the bounded producer queue to experience a slow consumer.
        time.sleep(0.25)
        digest = hashlib.sha256()
        count = 0
        while True:
            size = int(self.rfile.readline(80).split(b";")[0], 16)
            if not 0 <= size <= len(BLOCK):
                self.send_error(413)
                return
            block = self.rfile.read(size)
            if len(block) != size or self.rfile.read(2) != b"\r\n":
                self.send_error(400)
                return
            if not size:
                break
            digest.update(block)
            count += size
        if count != state.size or digest.hexdigest() != state.digest:
            self.send_error(422)
            return
        state.events.append(["PUT", 0, count])
        self.send_response(201)
        self.send_header("Content-Length", "0")
        self.send_header("Connection", "close")
        self.end_headers()


def peak_bytes(process):
    if os.name == "nt":
        import ctypes as c
        from ctypes import wintypes

        class Counters(c.Structure):
            _fields_ = [("cb", wintypes.DWORD), ("faults", wintypes.DWORD),
                        ("peak", c.c_size_t), ("rest", c.c_size_t * 7)]

        values = Counters(cb=c.sizeof(Counters))
        query = c.WinDLL("kernel32", use_last_error=True).K32GetProcessMemoryInfo
        if not query(wintypes.HANDLE(int(process._handle)), c.byref(values), values.cb):
            raise c.WinError(c.get_last_error())
        return values.peak
    import resource
    return resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss * 1024


def exercise(command, mib):
    if not 65 <= mib <= 8192:
        raise ValueError("Expected 65 to 8192 MiB")
    size = mib * 1024 * 1024
    digest = hashlib.sha256()
    for _ in range(0, size, len(BLOCK)):
        digest.update(BLOCK)
    with tempfile.TemporaryDirectory() as work, HTTPServer(("127.0.0.1", 0), Handler) as service:
        service.size, service.digest, service.events = size, digest.hexdigest(), []
        env = dict(os.environ, HOME=work, LOCALAPPDATA=work, APPDATA=work, XDG_CACHE_HOME=work,
                   XL_TEST_TRANSFER_PORT=str(service.server_port), XL_TEST_TRANSFER_BYTES=str(size),
                   XL_TEST_TRANSFER_SHA256=service.digest)
        server = threading.Thread(target=service.serve_forever, daemon=True)
        server.start()
        try:
            with subprocess.Popen(command, cwd=work, env=env, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT) as child:
                try:
                    output = child.communicate(timeout=750)[0].decode("utf8", "replace")
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.communicate()
                    raise
                if child.returncode or "LARGE_OK" not in output or "TRANSFER_OK" not in output:
                    raise RuntimeError(output[-1500:])
                peak = peak_bytes(child)
        finally:
            service.shutdown()
            server.join()
        if service.events != [["GET", 0, PREFIX], ["GET", PREFIX, size], ["PUT", 0, size]]:
            raise ValueError(service.events)
        return dict(passed=True, bytes=size, sha256=service.digest, events=service.events, peakWorkingSetBytes=peak)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path, help="Native Windows or Linux test/eco/transfer.xl executable")
    parser.add_argument("--mib", type=int, default=72)
    args = parser.parse_args()
    print(json.dumps(exercise([args.binary.resolve(strict=True)], args.mib)))
