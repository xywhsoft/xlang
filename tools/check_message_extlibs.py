"""Build, unpack and test messaging extensions without installing them."""
import argparse
from concurrent.futures import Future, ThreadPoolExecutor
import json
from pathlib import Path
import platform
import re
import shutil
import socket
import sys
import tempfile
import zipfile

from build_message_extlibs import static_sdk
from check_ml_extlibs import (PLATFORM, ROOT, WINDOWS, XL, archive_package, command, compiler_identity,
                              download, sha, tree, verify)

# The Windows SDK provides afunix.h but this libzmq version includes sys/socket.h under MinGW.
ZEROMQ = {
    "name": "zeromq", "version": "4.3.5", "source": "libzmq-4.3.5",
    "url": "https://codeload.github.com/zeromq/libzmq/tar.gz/refs/tags/v4.3.5",
    "sha256": "6c972d1e6a91a0ecd79c3236f04cf0126f2f4dfbbad407d72b4606a7ba93f9c6",
    "target": "libzmq-static", "library": "zmq", "headers": {"include/zmq.h": "zmq.h"},
    "notices": ["LICENSE", "AUTHORS"],
    "options": ["-DBUILD_SHARED=OFF", "-DBUILD_STATIC=ON", "-DBUILD_TESTS=OFF", "-DENABLE_DRAFTS=OFF",
                "-DWITH_DOC=OFF", "-DWITH_DOCS=OFF", "-DENABLE_WS=OFF",
                "-DWITH_LIBSODIUM=OFF", "-DENABLE_CURVE=OFF", "-DWITH_LIBBSD=OFF"]
               + (["-DZMQ_HAVE_IPC=OFF"] if WINDOWS else []),
}

NANOMSG = {
    "name": "nanomsg", "version": "1.2.1", "source": "nanomsg-1.2.1",
    "url": "https://codeload.github.com/nanomsg/nanomsg/tar.gz/refs/tags/1.2.1",
    "sha256": "2e6c20dbfcd4882e133c819ac77501e9b323cb17ae5b3376702c4446261fbc23",
    "target": "nanomsg", "library": "nanomsg",
    "headers": {"src/" + h + ".h": "nanomsg/" + h + ".h"
                for h in ("nn", "pair", "pipeline", "pubsub", "reqrep", "survey", "bus", "tcp", "ipc",
                          "inproc", "ws", "protocol", "transport")},
    "notices": ["COPYING", "AUTHORS"],
    # Both Windows receive callbacks take void *arg.
    "windows_patches": [("src/aio/worker_win.h", "void (*start)(struct nn_usock *);",
                         "void (*start)(void *);")],
    "options": ["-DNN_STATIC_LIB=ON", "-DNN_ENABLE_DOC=OFF", "-DNN_TESTS=OFF", "-DNN_TOOLS=OFF",
                "-DNN_ENABLE_NANOCAT=OFF"],
}

SPECS = {"nanomsg": NANOMSG, "zeromq": ZEROMQ}
PYZMQ = (
    ("30/0f/55f8c02c182856743b82dde46b2dc3e314edda7f1098c12a8227eeda0833/"
     "pyzmq-26.4.0-cp312-cp312-win_amd64.whl",
     "056a97aab4064f526ecb32f4343917a4022a5d9efb6b9df990ff72e1879e40be") if WINDOWS else
    ("41/59/56bbdc5689be5e13727491ad2ba5efd7cd564365750514f9bc8f212eef82/"
     "pyzmq-26.4.0-cp312-cp312-manylinux_2_17_x86_64.manylinux2014_x86_64.whl",
     "66c760d0226ebd52f1e6b644a9e839b5db1e107a23f2fcd46ec0569a4fdd4e63")
)


def library_name(name):
    return f"xlang_{name}.dll" if WINDOWS else f"libxlang_{name}.so"


def build(work, spec, sdk, cxx):
    name = spec["name"]
    binding = ROOT / "lib/bindings" / name
    package = work / "extlibs" / name
    lib = package / "native" / library_name(name)
    lib.parent.mkdir(parents=True)
    for part in ("src", "include", "examples", "test"):
        shutil.copytree(binding / part, package / part)
    shutil.copy2(binding / "README.md", package)
    for notice in spec["notices"]:
        shutil.copy2(sdk / notice, package)
    flags = ["-std=c++17", "-O2", "-Wall", "-Wextra", "-shared", "-s", "-I", sdk / "include",
             "-I", package / "include", "-I", XL.parent / "include"]
    if name == "zeromq":
        prefix = "xl_zmq_"
        flags.append("-DZMQ_STATIC")
    else:
        prefix = "xl_nn_"
        flags.append("-DNN_STATIC_LIB")
    link = [sdk / "core.a", "-Wl,--gc-sections"]
    if WINDOWS:
        header = (package / f"include/xl_{name}.h").read_text(encoding="utf-8")
        exports = re.findall(rf"\b({prefix}\w+)\(", header)
        (work / "binding.def").write_text("EXPORTS\n" + "\n".join(exports) + "\n", encoding="ascii")
        link.extend(["-lws2_32", "-liphlpapi", "-ladvapi32", "-lrpcrt4", "-lmswsock",
                     "-static", "-Wl,--no-insert-timestamp", "binding.def"])
    else:
        (work / "binding.map").write_text("{ global: " + prefix + "*; local: *; };\n", encoding="ascii")
        flags.extend(["-fPIC", "-pthread"])
        link.append("-Wl,--version-script=binding.map")
    command([cxx, *flags, binding / "native/binding.cc", *link, "-o", lib.relative_to(work)], work)
    path = "native/" + lib.name
    manifest = {
        "name": name, "version": "2.1.0", "format": "xlang-package-1",
        "kind": "demo6-extlib", "abiVersion": "1",
        "artifact": {"kind": "source", "xlSources": [f"src/{name}.xl"], "includeDirs": ["include"]},
        "links": [path], "loadlibs": [path], "dependencies": [],
        "native": {"singleton": True, "loadName": lib.name, "version": spec["version"],
                   "linkage": "dynamic", "platform": PLATFORM, "sha256": sha(lib)},
    }
    (package / "xlang.package.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return archive_package(package, work)


def nn_peer():
    # Independent implementation of the PAIR handshake and TCP length prefix.
    hello = b"\0SP\0\0\x10\0\0"
    payload = b"a\0" * 65536

    def exact(conn, count):
        data = bytearray()
        while len(data) < count:
            chunk = conn.recv(count - len(data))
            if not chunk:
                raise EOFError("Truncated SP stream")
            data.extend(chunk)
        return bytes(data)

    def expect(conn, message):
        if int.from_bytes(exact(conn, 8), "big") != len(message) or exact(conn, len(message)) != message:
            raise ValueError("Unexpected SP message")

    def send(conn, message):
        conn.sendall(len(message).to_bytes(8, "big") + message)

    def handshake(conn):
        conn.settimeout(15)
        conn.sendall(hello)
        if exact(conn, 8) != hello:
            raise ValueError("Expected SP PAIR handshake")

    def serve(ready, mode):
        with socket.socket() as server:
            server.settimeout(30)
            server.bind(("127.0.0.1", 0))
            server.listen(1)
            ready.set_result(f"tcp://127.0.0.1:{server.getsockname()[1]}")
            with server.accept()[0] as conn:
                handshake(conn)
                expect(conn, mode.encode("ascii"))
                expect(conn, b"")
                expect(conn, payload)
                send(conn, payload)
                expect(conn, b"received")
            with server.accept()[0] as conn:
                handshake(conn)
                send(conn, b"\0\xffnew")
                expect(conn, b"ack")
                send(conn, b"")
        return mode

    info = {"peer": "Python socket", "transport": "SP PAIR TCP loopback", "handshake": hello.hex(),
            "payloadBytes": len(payload), "connectionsPerMode": 2}
    return "stream.xl", serve, info


def zmq_peer(work, fetch):
    if sys.version_info[:2] != (3, 12) or sys.implementation.name != "cpython":
        raise RuntimeError("Use CPython 3.12 x64 for the pinned PyZMQ peer")
    path, digest = PYZMQ
    wheel = work.parent / "downloads" / Path(path).name
    download(wheel, "https://files.pythonhosted.org/packages/" + path, digest, fetch)
    with zipfile.ZipFile(wheel) as archive:
        archive.extractall(work / "reference")
    sys.path.insert(0, str(work / "reference"))
    import zmq
    if not Path(zmq.__file__).is_relative_to(work / "reference") or zmq.__version__ != "26.4.0":
        raise RuntimeError("Expected pinned PyZMQ peer")

    def serve(ready, mode):
        identity = mode.encode("ascii")
        payload = b"a\0" * 65536
        with zmq.Context() as context, context.socket(zmq.ROUTER) as router:
            router.linger = 1000
            router.sndtimeo = 10000
            router.rcvtimeo = 30000
            router.router_mandatory = 1
            router.bind("tcp://127.0.0.1:*")
            ready.set_result(router.getsockopt_string(zmq.LAST_ENDPOINT))
            if router.recv_multipart() != [identity, b"", "消息".encode(), b"\0\xff", payload]:
                raise RuntimeError("Unexpected DEALER message")
            router.send_multipart([identity, payload, b"\xff\0", b"", b"OK"])
            if router.recv_multipart() != [identity, b"ack"]:
                raise RuntimeError("Missing DEALER acknowledgement")
            router.send_multipart([identity, b"done"])
        return mode

    info = {"pyzmq": zmq.__version__, "libzmq": zmq.zmq_version(), "wheelSha256": digest,
            "payloadBytes": 131072, "transport": "DEALER/ROUTER TCP loopback"}
    return "router.xl", serve, info


def exercise(package, work, args):
    script, serve, info = zmq_peer(work, args.fetch) if package.name == "zeromq" else nn_peer()
    tasks = []

    def run_peer(ready, mode):
        try:
            return serve(ready, mode)
        except Exception as exc:
            if not ready.done():
                ready.set_exception(exc)
            raise

    def launch(mode):
        ready = Future()
        tasks.append(pool.submit(run_peer, ready, mode))
        return [ready.result(timeout=15), mode]

    def prepare(case, source):
        return launch if source.name == script else []

    with ThreadPoolExecutor(max_workers=1) as pool:
        tests = verify(package, package / "native" / library_name(package.name), work, prepare=prepare)
        info["modes"] = [task.result(timeout=35) for task in tasks]
        if info["modes"] != ["jit", "aot"]:
            raise RuntimeError("Missing peer exchange")
    return tests, info


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name", choices=SPECS)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    spec = SPECS[args.name]
    base = args.work.resolve()
    if base.is_relative_to(ROOT):
        parser.error("Use a work directory outside the repository")
    if platform.system() not in ("Windows", "Linux") or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows or Linux x64")
    binding = ROOT / "lib/bindings" / args.name
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"{args.name}-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(binding)
    sdk = static_sdk(work, spec, args.cc, args.cxx, args.fetch)
    archive, package = build(work, spec, sdk, args.cxx)
    tests, reference = exercise(package, work, args)
    report = {
        "name": args.name, "platform": PLATFORM, "compiler": compiler, "sources": sources,
        "upstreamVersion": spec["version"], "upstreamSha256": spec["sha256"], "upstreamUrl": spec["url"],
        "coreSha256": sha(sdk / "core.a"), "tests": tests, "reference": reference, "installed": False,
        "native": tree(package / "native"), "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "tools": {name: command([name, "--version"], work).splitlines()[0] for name in (args.cc, args.cxx, "cmake")},
        "builders": {name: sha(ROOT / "tools" / name)
                     for name in ("build_message_extlibs.py", "check_message_extlibs.py", "check_ml_extlibs.py")},
        "checks": ["check", "JIT", "AOT", "TCP peer exchange", "timeouts and invalid socket state",
                   "multi-socket read/write polling, timeouts, duplicate inputs and capacity"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"{args.name}-{PLATFORM}-repeat-", dir=base))
        second, _ = build(other, spec, sdk, args.cxx)
        if sha(archive) != sha(second):
            raise ValueError(f"Rebuild differs: {second}")
        report["rebuild"] = {"archive": second.as_posix(), "archiveSha256": sha(second)}
        report["checks"].append("byte-identical package rebuild reusing the same upstream static library")
    if compiler_identity() != compiler or tree(binding) != sources:
        raise RuntimeError("Compiler or binding changed during verification")
    (work / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"Verified {len(tests)} cases in {package}")


if __name__ == "__main__":
    main()
