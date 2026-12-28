"""Exercise the source FTP client against loopback pyftpdlib and interrupted transfers."""
import argparse
from contextlib import contextmanager
import hashlib
import json
import logging
from pathlib import Path
import platform
import shutil
import socket
import socketserver
import sys
import tarfile
import tempfile
import threading

from check_ml_extlibs import (PLATFORM, ROOT, EXPECTED, archive_package, compiler_identity, download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/ftp"
HOST = "127.0.0.1"
PACKAGES = {
    "https://files.pythonhosted.org/packages/f9/42/8751c5f58ae59b09e070da4fa322ae9693a340d2cc456b5a380b2c1ee47a/pyftpdlib-2.2.0.tar.gz":
        "4ba0642078792df63dd3b2e9c8f838f2a3ecf428c7518d5921c0530d53512acf",
    "https://files.pythonhosted.org/packages/4e/43/035dfe0cb01687c1940fdc008f46a43c41067e226e862df49327469764a0/pyasyncore-1.0.5.tar.gz":
        "dd483d5103a6d59b66b86e0ca2334ad43dca732ff23a0ac5d63c88c52510542e",
    "https://files.pythonhosted.org/packages/ec/d2/b41df9021c12ca314146abcde7bdd3d9d37d44cc01559d7f13df459ee586/pyasynchat-1.0.5.tar.gz":
        "36665473ae730dac51e6d7dad70f8295962120c830ab692f0a31efba32687e24",
}
PAYLOAD = bytes(range(256)) * 4096 + b"end"
DIGEST = hashlib.sha256(PAYLOAD).hexdigest()


def dependencies(work, fetch):
    for url, expected in PACKAGES.items():
        archive = work.parent / "downloads" / url.split("/")[-1]
        download(archive, url, expected, fetch)
        with tarfile.open(archive) as tar:
            tar.extractall(work, filter="data")
        sys.path.insert(0, str(work / archive.name[:-7]))


def build(work):
    package = work / "extlibs/ftp"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


class Faults(socketserver.StreamRequestHandler):
    def send(self, text):
        self.wfile.write((text + "\r\n").encode("ascii"))

    def request_line(self):
        return self.rfile.readline(8192).decode("ascii").rstrip("\r\n")

    def handle(self):
        self.connection.settimeout(25)
        self.send("120 Wait")
        self.send("220-Welcome")
        self.send("200 This line does not terminate the greeting")
        self.send("220 Ready")
        user = self.request_line()
        if not user.startswith("USER "):
            return
        mode = user[5:]
        if mode == "invalid":
            self.send("230!malformed")
            self.server.observed.append(mode)
            return
        if mode == "timeout":
            if self.rfile.read(1) == b"":
                self.server.observed.append(mode)
            return
        self.send("230 Logged in")
        if self.request_line() != "TYPE I":
            return
        self.send("200 Binary")
        if self.request_line() != "PWD":
            return
        self.send('257 "/test""path" is current')
        restart = mode not in ("abort", "drop")
        if restart:
            if self.request_line() != "SIZE partial":
                return
            fail = {"nosize": "502 No SIZE", "badsize": "213 -1",
                    "huge": "213 9223372036854775808", "long": "213 2"}
            if mode in fail:
                self.send(fail[mode])
                self.server.observed.append(mode)
                return
            self.send("213 9")
        if self.request_line() != "EPSV":
            return
        with socket.create_server((HOST, 0)) as listener:
            listener.settimeout(20)
            self.send(f"229 Passive (|||{listener.getsockname()[1]}|)")
            data, _ = listener.accept()
            with data:
                if restart:
                    if self.request_line() != "REST 3":
                        return
                    if mode == "norest":
                        self.send("502 No restart")
                        self.server.observed.append(mode)
                        return
                    self.send("350 Restart accepted")
                if self.request_line() != "RETR partial":
                    return
                if mode == "refused":
                    self.send("550 Not available")
                    self.server.observed.append(mode)
                    return
                self.send("150 Data")
                data.sendall({"ignored": b"old123456", "short": b"1234", "incomplete": b"123456"}.get(mode, b"partial"))
        if restart and mode != "incomplete":
            self.send("226 Done")
        if mode == "abort":
            self.send("426 Transfer aborted")
        self.server.observed.append(mode)


@contextmanager
def peers(work):
    from pyftpdlib.authorizers import DummyAuthorizer
    from pyftpdlib.handlers import FTPHandler
    from pyftpdlib.log import config_logging
    from pyftpdlib.servers import FTPServer

    config_logging(level=logging.ERROR)
    uploads = []
    counts = {"epsv": 0, "pasv": 0, "offsets": []}

    class Standard(FTPHandler):
        auth_failed_timeout = 0.05
        authorizer = DummyAuthorizer()

        def ftp_REST(self, line):
            counts["offsets"].append(int(line))
            return super().ftp_REST(line)

        def on_file_received(self, filename):
            if Path(filename).name == "large":
                uploads.append(sha(Path(filename)))

        def ftp_EPSV(self, line):
            counts["epsv"] += 1
            return super().ftp_EPSV(line)

    class Fallback(Standard):
        # A different advertised address tests that the control peer wins.
        masquerade_address = "192.0.2.1"

        def ftp_EPSV(self, line):
            self.respond("502 EPSV not implemented")

        def ftp_PASV(self, line):
            counts["pasv"] += 1
            return super().ftp_PASV(line)

    home = work / "server"
    home.mkdir()
    (home / "reference.bin").write_bytes(PAYLOAD)
    Standard.authorizer.add_user("local", "fixture", str(home), perm="elradfmw")
    Standard.authorizer.add_anonymous(str(home), perm="elr")
    primary = FTPServer((HOST, 0), Standard)
    fallback = FTPServer((HOST, 0), Fallback, ioloop=primary.ioloop)
    with socketserver.ThreadingTCPServer((HOST, 0), Faults) as faults:
        faults.observed = []
        stop = threading.Event()

        def serve():
            while not stop.is_set():
                primary.serve_forever(timeout=0.03, blocking=False, handle_exit=False)

        threads = [threading.Thread(target=serve),
                   threading.Thread(target=faults.serve_forever, args=(0.05,))]
        for thread in threads:
            thread.start()
        try:
            ports = [str(s.socket.getsockname()[1]) for s in (primary, fallback, faults)]
            yield ports, uploads, counts, faults.observed
        finally:
            stop.set()
            faults.shutdown()
            for thread in threads:
                thread.join()
            primary.close_all()
    if list(home.iterdir()) != [home / "reference.bin"] or sha(home / "reference.bin") != DIGEST:
        raise ValueError("Unexpected server contents")


def exercise(work, package):
    outputs = []
    resumed = []
    examples = []
    EXPECTED["ftp"]["examples/resume.xl"] = str(len(PAYLOAD) - 4096) + "\n"

    def prepare(case, source):
        if source.name == "download.xl":
            return [ports[0]]
        if source.name == "interrupted.xl":
            return lambda mode: [ports[2], mode]
        if source.name == "resume.xl" and source.parent.name == "examples":
            def example(mode):
                path = case / (mode + ".bin")
                path.write_bytes(PAYLOAD[:4096])
                examples.append(path)
                return [ports[0], path, DIGEST]
            return example
        if source.name == "resume.xl":
            def resume_arguments(mode):
                for method, offset in (("epsv", 65539), ("pasv", 262147)):
                    prefix = case / f"{mode}.{method}"
                    prefix.write_bytes(PAYLOAD[:offset])
                    resumed.extend([prefix, case / f"{mode}.{method}.new"])
                return [*ports[:2], mode, DIGEST]
            return resume_arguments
        if source.name == "exchange.xl":
            def arguments(mode):
                for method in ("epsv", "pasv"):
                    filename = case / f"{mode}.{method}"
                    filename.write_bytes(PAYLOAD)
                    outputs.append(filename.with_suffix(filename.suffix + ".out"))
                return [*ports[:2], mode]
            return arguments
        return []

    with peers(work) as (ports, uploads, counts, interrupted):
        tests = verify(package, None, work, prepare=prepare)
    if uploads != [DIGEST] * 4 or [sha(path) for path in outputs] != uploads:
        raise ValueError("Server upload or client download mismatch")
    if min(counts["epsv"], counts["pasv"]) < 2 or list(work.glob("case-*/ftp-*.tmp")):
        raise ValueError("Missing passive mode coverage or leaked staging file")
    if (counts["offsets"] != [4096, 4096] + [65539, 5, 262147, 5] * 2
            or [sha(p) for p in resumed + examples] != [DIGEST] * 10):
        raise ValueError(f"Unexpected REST commands or incorrect download: {counts}")
    modes = ["abort", "drop", "invalid", "timeout", "nosize", "badsize", "huge", "long",
             "norest", "refused", "ignored", "short", "incomplete"] * 2
    if sorted(interrupted) != sorted(modes):
        raise ValueError(f"Missing interrupted sessions: {interrupted}")
    return tests, {"payloadBytes": len(PAYLOAD), "sha256": DIGEST, "uploadsChecked": len(uploads),
                   "downloadsChecked": len(outputs), "resumeAndFreshFilesChecked": len(resumed) + len(examples),
                   "passiveCommands": counts, "interrupted": sorted(interrupted)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info < (3, 12):
        parser.error("Use an external work directory and Python 3.12+")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"ftp-{PLATFORM}-", dir=base))
    print(work, flush=True)
    dependencies(work, args.fetch)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in ("check_ftp_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, exchange = exercise(work, package)
    report = {
        "name": "ftp", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "loopback": exchange, "testDependencies": PACKAGES, "builders": builders,
        "checks": ["check", "JIT", "AOT", "pyftpdlib 2.2.0, EPSV and PASV with ignored alternate address",
                   "anonymous, wrong password, reconnect, directories, rename, remove, listing and binary transfers",
                   "server and client SHA-256 checks in both modes, empty files and transfer limits",
                   "SIZE, REST before RETR, preserved prefix, digest mismatch, ignored or refused restart and short data",
                   "multi-line greetings, timeouts, bad replies, abort, EOF before completion, atomic destination"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"ftp-{PLATFORM}-repeat-", dir=base))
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
