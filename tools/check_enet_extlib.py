"""Build a pinned ENet package and verify independent loopback hosts without installing it."""
import argparse
from contextlib import ExitStack, contextmanager
import json
from pathlib import Path
import platform
import re
import shutil
import socket
import subprocess
import tarfile
import tempfile
import threading
import time

from check_ml_extlibs import (PLATFORM, ROOT, WINDOWS, XL, archive_package, command, compiler_identity,
                              download, sha, tree, verify)


BINDING = ROOT / "lib/bindings/enet"
VERSION = "1.3.18"
URL = f"https://codeload.github.com/lsalzman/enet/tar.gz/refs/tags/v{VERSION}"
DIGEST = "28603c895f9ed24a846478180ee72c7376b39b4bb1287b73877e5eae7d96b0dd"
LIBRARY = "xlang_enet.dll" if WINDOWS else "libxlang_enet.so"
LINK = ["-lws2_32", "-lwinmm", "-static", "-Wl,--no-insert-timestamp"] if WINDOWS else []
UNITS = ["callbacks", "compress", "host", "list", "packet", "peer", "protocol", "win32" if WINDOWS else "unix"]


def upstream(work, cc, fetch):
    archive = work.parent / "downloads" / f"enet-{VERSION}.tar.gz"
    download(archive, URL, DIGEST, fetch)
    root = work / "upstream"
    with tarfile.open(archive) as source:
        for item in source:
            rel = Path(item.name).relative_to(f"enet-{VERSION}")
            if not item.isfile():
                continue
            target = (root / rel).resolve()
            if not target.is_relative_to(root):
                raise ValueError("Unsafe upstream path")
            target.parent.mkdir(parents=True, exist_ok=True)
            with source.extractfile(item) as data, target.open("xb") as output:
                shutil.copyfileobj(data, output)
    flags = ["-std=c11", "-O2", "-DNDEBUG", "-Iupstream/include", "-ffunction-sections", "-fdata-sections"]
    if not WINDOWS:
        flags += ["-fPIC", "-D_DEFAULT_SOURCE", *["-DHAS_" + name + "=1" for name in
                  ("FCNTL", "POLL", "GETADDRINFO", "GETNAMEINFO", "INET_PTON", "INET_NTOP",
                   "MSGHDR_FLAGS", "SOCKLEN_T")]]
    command([cc, *flags, "-c", *["upstream/" + name + ".c" for name in UNITS]], work)
    return [name + ".o" for name in UNITS]


def build(work, cc, fetch):
    objects = upstream(work, cc, fetch)
    package = work / "extlibs/enet"
    library = package / "native" / LIBRARY
    library.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(BINDING / part, package / part)
    shutil.copy2(BINDING / "README.md", package)
    shutil.copy2(work / "upstream/LICENSE", package)
    header = (package / "include/xl_enet.h").read_text(encoding="utf-8")
    exports = re.findall(r"\b(xl_enet_\w+)\(", header)
    flags = ["-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-Iupstream/include",
             "-Iextlibs/enet/include", "-isystem", XL.parent / "include"]
    if WINDOWS:
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        links = ["binding.def", *LINK]
    else:
        (work / "binding.map").write_text("{ global: xl_enet_*; local: *; };\n", encoding="ascii")
        flags += ["-fPIC", "-D_DEFAULT_SOURCE"]
        links = ["-Wl,--version-script=binding.map"]
    command([cc, *flags, "-c", BINDING / "native/binding.c", "-o", "binding.o"], work)
    command([cc, "-shared", "-s", "binding.o", *objects, "-Wl,--gc-sections", *links,
             "-o", library.relative_to(work)], work)
    path = "native/" + LIBRARY
    manifest = {
        "name": "enet", "version": "2.0.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": ["src/legacy.xl", "src/enet.xl"], "includeDirs": ["include"]},
        "links": [path], "loadlibs": [path], "dependencies": [],
        "native": {"singleton": True, "loadName": LIBRARY, "version": VERSION,
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(library)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def reference(work, cc):
    binary = work / ("enet_peer.exe" if WINDOWS else "enet_peer")
    command([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-Iupstream/include",
             ROOT / "tools/fixtures/enet_peer.c", *[name + ".o" for name in UNITS],
             *LINK, "-o", binary.name], work)
    return binary


@contextmanager
def server(binary, case, mode):
    ready = case / f"{mode}.port"
    process = subprocess.Popen([binary, ready], cwd=case, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               creationflags=subprocess.CREATE_NO_WINDOW if WINDOWS else 0)
    try:
        until = time.monotonic() + 45
        while time.monotonic() < until:
            if process.poll() is not None:
                raise RuntimeError(f"ENet peer exited early: {process.returncode}")
            if ready.exists() and ready.read_bytes().endswith(b"\n"):
                break
            time.sleep(0.025)
        else:
            raise TimeoutError("ENet peer startup timed out")
        yield ("127.0.0.1", int(ready.read_bytes())), process
    finally:
        if process.poll() is None:
            process.terminate()
        process.communicate(timeout=15)


@contextmanager
def relay(backend):
    stop = threading.Event()
    failures = []
    info = {"clientDatagrams": 0, "serverDatagrams": 0, "attempts": 0, "dropped": 0}
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.bind(("127.0.0.1", 0))
        udp.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1024 * 1024)
        udp.settimeout(0.25)

        def route():
            client = None
            while not stop.is_set():
                try:
                    packet, source = udp.recvfrom(65535)
                except socket.timeout:
                    continue
                if source == backend:
                    info["serverDatagrams"] += 1
                    if client is not None:
                        udp.sendto(packet, client)
                else:
                    if source[0] != "127.0.0.1" or (client and client != source):
                        raise ValueError("Unexpected ENet peer")
                    client = source
                    info["clientDatagrams"] += 1
                    if b"xlang-enet-prove-retry" in packet:
                        info["attempts"] += 1
                        if info["attempts"] == 1:
                            info["dropped"] += 1
                            continue
                    udp.sendto(packet, backend)

        def worker():
            try:
                route()
            except Exception as error:
                failures.append(error)

        thread = threading.Thread(target=worker, daemon=True)
        thread.start()
        try:
            yield str(udp.getsockname()[1]), info
        finally:
            stop.set()
            thread.join(timeout=5)
            if thread.is_alive():
                raise RuntimeError("ENet relay did not stop")
            if failures:
                raise failures[0]


def collect(process, info):
    out, err = process.communicate(timeout=15)
    if process.returncode or out.strip() != b"OK bytes=131072 ordered=128":
        raise RuntimeError(f"ENet peer exited with {process.returncode}: {out!r} {err!r}")
    if info["attempts"] < 2 or info["dropped"] != 1 or min(info["clientDatagrams"], info["serverDatagrams"]) < 80:
        raise RuntimeError(f"Missing retransmission or fragmentation: {info}")
    return {**info, "echoBytes": 131072, "orderedPackets": 128}


def exercise(work, cc, package):
    binary = reference(work, cc)
    active = {}
    with ExitStack() as peers:
        def prepare(case, source):
            def arguments(mode):
                addr, proc = peers.enter_context(server(binary, case, mode))
                port, stats = peers.enter_context(relay(addr))
                active[mode] = (proc, stats)
                return [port]
            return arguments if source.name == "upstream.xl" else []

        tests = verify(package, package / "native" / LIBRARY, work, prepare=prepare)
        reports = {mode: collect(*active[mode]) for mode in ("jit", "aot")}
    return tests, reports


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Use a work directory outside the repository")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"enet-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_enet_extlib.py", "fixtures/enet_peer.c", "check_ml_extlibs.py")}
    archive, package = build(work, args.cc, args.fetch)
    print("Built and unpacked", archive, flush=True)
    tests, reports = exercise(work, args.cc, package)
    report = {
        "name": "enet", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "native": {"name": LIBRARY, "sha256": sha(package / "native" / LIBRARY),
                   "compiler": command([args.cc, "--version"], work).splitlines()[0],
                   "licenseSha256": sha(package / "LICENSE")},
        "reference": {"version": VERSION, "url": URL, "upstreamSha256": DIGEST, "modes": reports},
        "builders": builders,
        "checks": ["check", "JIT", "AOT", "legacy fixtures and invalid inputs",
                   "independent upstream C peer, loss, retransmission, fragmentation, ordering, disconnect data",
                   "single-slot reconnect, stale peers, drain, immediate disconnect, silent timeout",
                   "broadcast, unreliable fragmentation, unsequenced, queue limits, retained payloads",
                   "range coder and CRC32, including empty reliable packets"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"enet-{PLATFORM}-repeat-", dir=base))
        second, unpacked = build(other, args.cc, False)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second),
                             "nativeSha256": sha(unpacked / "native" / LIBRARY)}
        report["checks"].append("byte-identical archives after two full builds of upstream and binding")
    if compiler_identity() != compiler or tree(BINDING) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    if any(sha(ROOT / "tools" / name) != digest for name, digest in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
