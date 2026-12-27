"""Check IPv4 mDNS resolution against Python Zeroconf on loopback."""
import argparse
from contextlib import contextmanager
import json
from pathlib import Path
import platform
import secrets
import shutil
import socket
import sys
import tempfile
import zipfile

from check_ml_extlibs import PLATFORM, ROOT, WINDOWS, archive_package, compiler_identity, download, sha, tree, verify


BINDING = ROOT / "lib/bindings/mdns"
WHEELS = {
    "zeroconf-0.148.0-cp312-cp312-win_amd64.whl": (
        "8e/42/a2d61df82086ddd32b9a5870ac683e8e5038cae38e2433c4fa03fe044235",
        "cec84ae7028db4a3addcc18628d12456cf39a9e973abee4a41e3b94d0db7df4c"),
    "ifaddr-0.2.0-py3-none-any.whl": (
        "9c/1f/19ebc343cc71a7ffa78f17018535adc5cbdd87afb31d7c34874680148b32",
        "085e0305cfe6f16ab12d72e2024030f5d52674afad6911bb1eee207177b8a748"),
}


def install_test_dependencies(work, fetch):
    packages = work / "python"
    packages.mkdir(exist_ok=True)
    for name, (path, digest) in WHEELS.items():
        cached = work.parent / "downloads" / name
        download(cached, f"https://files.pythonhosted.org/packages/{path}/{name}", digest, fetch)
        with zipfile.ZipFile(cached) as wheel:
            wheel.extractall(packages)
    sys.path.insert(0, str(packages))


def build(work):
    package = work / "extlibs/mdns"
    shutil.copytree(BINDING, package)
    return archive_package(package, work)


@contextmanager
def registered():
    from zeroconf import IPVersion, ServiceInfo, Zeroconf

    name = "xl" + secrets.token_hex(6)
    service = "_xlmedia._tcp.local."
    host = name + ".local."
    instance = "测试 " + name
    info = ServiceInfo(service, instance + "." + service, addresses=[socket.inet_aton("127.0.0.1")],
                       port=17653, properties={b"path": "/测试".encode("utf-8"), b"id": b"\0\xff"}, server=host)
    zc = Zeroconf(interfaces=["127.0.0.1"], ip_version=IPVersion.V4Only)
    try:
        zc.register_service(info)
        try:
            yield instance, service, host
        finally:
            zc.unregister_service(info)
    finally:
        zc.close()


def exercise(work, package, args):
    install_test_dependencies(work, args.fetch)
    import zeroconf
    if zeroconf.__version__ != "0.148.0" or not Path(zeroconf.__file__).is_relative_to(work / "python"):
        raise RuntimeError("Unexpected Zeroconf fixture")
    modes = []

    def prepare(case, source):
        if source.name == "resolve.xl":
            return [instance, service, "127.0.0.1"]
        if source.name == "service.xl":
            def arguments(mode):
                modes.append(mode)
                return [instance, service, host]
            return arguments
        return []

    with registered() as (instance, service, host):
        tests = verify(package, None, work, prepare=prepare)
    if modes != ["jit", "aot"]:
        raise RuntimeError("Missing mDNS interoperability checks")
    return tests, {"zeroconf": zeroconf.__version__, "sha256": {k: v[1] for k, v in WHEELS.items()},
                   "interface": "127.0.0.1", "service": service, "port": 17653, "modes": modes}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true")
    parser.add_argument("--verify-rebuild", action="store_true")
    args = parser.parse_args()
    base = args.work.resolve()
    if base.is_relative_to(ROOT) or sys.version_info[:2] != (3, 12) or sys.implementation.name != "cpython":
        parser.error("Choose an external work directory and CPython 3.12")
    if not WINDOWS or platform.machine().lower() not in ("amd64", "x86_64"):
        parser.error("Use Windows x64 for the pinned mDNS fixture")
    base.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix=f"mdns-{PLATFORM}-", dir=base))
    print(work, flush=True)
    compiler, sources = compiler_identity(), tree(BINDING)
    builders = {name: sha(ROOT / "tools" / name) for name in
                ("check_mdns_extlib.py", "check_ml_extlibs.py", "check_core_extlibs.py")}
    archive, package = build(work)
    tests, reference = exercise(work, package, args)
    report = {
        "name": "mdns", "platform": PLATFORM, "compiler": compiler, "sources": sources, "tests": tests,
        "installed": False, "archive": archive.as_posix(), "archiveSha256": sha(archive),
        "reference": reference, "builders": builders,
        "checks": ["check", "JIT", "AOT", "Python Zeroconf loopback service and ephemeral IPv4 multicast client",
                   "named SRV, TXT and A lookups with UTF-8 and binary properties, missing host timeout",
                   "compressed names, PTR, TTL zero, invalid IDs, pointers, question mismatch, truncated replies"],
    }
    if args.verify_rebuild:
        other = Path(tempfile.mkdtemp(prefix=f"mdns-{PLATFORM}-repeat-", dir=base))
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
