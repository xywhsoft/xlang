"""Cross-build selected source packages on Windows and run the ELF tests in isolated Linux RAM."""
import argparse
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

from check_core_extlibs import PACKAGES, reference_case, require_typed_catches
from check_ml_extlibs import ROOT, WINDOWS, XL, compiler_identity, fixtures, sha, tree
from core_device_guest import CLANG
from core_linux_guest import initrd, prepare_guest, start


INIT = """#!/bin/sh
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
[ -e /lib64 ] || ln -s /lib /lib64
mount -t proc proc /proc
mount -t sysfs sysfs /sys
test -c /dev/null || exit 1
mkdir -p /tmp
cd /tmp || exit 1
failed() {
    echo "FAILED $1"
    head -c 1200 /tmp/current
    poweroff -f
    exit 1
}
"""


def stage(work, name):
    packages = {}
    for dep in (["vectordb", name] if name == "embeddings" else [name]):
        folder = work / "extlibs" / dep
        shutil.copytree(PACKAGES / dep, folder)
        packages[dep] = tree(folder)
        for source in folder.rglob("*.xl"):
            require_typed_catches(source)
    return work / "extlibs" / name, packages


def cases(package, work):
    if package.name == "canbus":
        # Both of these require direct kernel sockets. Run before starting socketcand.
        yield package / "integration/loopback.xl", "000102ff\n", ""
        yield package / "integration/socketcan.xl", "", ""
    for source, expected in fixtures(package, work):
        args = ""
        if package.name == "canbus":
            if source.name == "stream.xl":
                # This case needs the independent Python peer on the Windows host.
                continue
            if source.name in ("demo.xl", "virtual.xl"):
                args = " 29536"
        if package.name == "ntp":
            from core_ntp_linux import ARGUMENTS
            args = ARGUMENTS.get(source.name, "")
        if package.name == "nsq":
            from core_nsq_linux import SCENARIOS
            if source.name == "wire.xl":
                # The independent Python wire peer runs in check_nsq_extlib.py.
                continue
            if source.stem in SCENARIOS:
                args = f" 4150 {source.stem}"
        if package.name == "embeddings" and source.parent == package / "examples":
            args = " /drinks.vec"
        if package.name == "pptx":
            from core_pptx_linux import arguments
            args = arguments(source)
        if package.name == "prometheus":
            from core_prometheus_linux import arguments
            args = arguments(source)
        if package.name == "pkg.math" and source.name == "comparison.xl":
            args = " linux.csv"
        if package.name == "pcap" and source.name == "exchange.xl":
            args = " linux"
        yield source, expected, args
    if package.name == "vectordb":
        source, expected = reference_case(work)
        yield source, expected, ""
        from check_vectordb_extlib import precision_reference
        source, _ = precision_reference(work)
        yield source, "", ""
    if package.name == "embeddings":
        from check_embeddings_extlib import precision_reference
        yield precision_reference(work), "", ""
    if package.name == "dataframe":
        from check_dataframe_extlib import EXCHANGE, sql_reference, window_reference
        source, expected, _ = sql_reference(work)
        yield source, expected, ""
        yield EXCHANGE, "", " actual.tsv"
        windows, _ = window_reference(work)
        yield windows, "", ""


def pcap_samples(work, files, fetch):
    import io
    from check_pcap_extlib import COUNT, NAMES, WHEEL, WHEEL_SHA, captures, reference, sections

    dpkt = reference(work, fetch)
    digests = {}
    for name in NAMES:
        data = b"".join(captures(dpkt, name))
        reader = dpkt.pcapng.Reader if name.endswith("ng") else dpkt.pcap.Reader
        if sum(1 for _ in reader(io.BytesIO(data))) != COUNT:
            raise ValueError(f"Unexpected number of records in {name}")
        files[name] = data
        digests[name] = hashlib.sha256(data).hexdigest()
    files["mixed.pcapng"] = sections(dpkt.pcapng)
    return {"wheel": WHEEL, "wheelSha256": WHEEL_SHA, "packetsPerFile": COUNT,
            "identicalOutputs": digests, "mixedSectionsSha256": hashlib.sha256(files["mixed.pcapng"]).hexdigest()}


def prepare(work, package, fetch):
    tests, files, script = [], {}, [INIT]
    reference = None
    env = dict(os.environ, XLANG_SDK_ROOT=str(work / "sdk"), XLANG_PACKAGE_PATH="")
    if package.name == "canbus":
        from core_canbus_linux import START, GATEWAY, STOP, inputs
        reference = inputs(work, files, fetch)
        script.append(START)
    if package.name == "ntp":
        from core_ntp_linux import AFTER, BEFORE, START, inputs
        reference = inputs(work, files)
        script.append(START)
    if package.name == "prometheus":
        from core_prometheus_linux import inputs
        reference = inputs(files)
        script.append("ifconfig lo 127.0.0.1 up || failed loopback")
    if package.name == "nsq":
        from core_nsq_linux import START, broker
        reference = broker(work, files, fetch)
        script.append(START)
    if package.name == "dataframe":
        from check_dataframe_extlib import csv_reference
        _, reference = csv_reference(work)
        for name in ("records.csv", "expected.tsv"):
            files[name] = (work / name).read_bytes()
        script.append("cp /records.csv records.csv || failed input-csv")
    if package.name == "pptx":
        from check_pptx_extlib import sample_png
        files["sample.png"] = sample_png()
    if package.name == "embeddings":
        files["drinks.vec"] = (package / "examples/drinks.vec").read_bytes()
    if package.name == "pkg.math":
        from check_pkg_math_extlib import samples, prepare_inputs
        prepare_inputs(work, samples())
        files["inputs.json"] = (work / "inputs.json").read_bytes()
        script.append("cp /inputs.json inputs.json || failed inputs")
    for i, (source, expected, args) in enumerate(cases(package, work)):
        exchange = package.name == "pcap" and source.name == "exchange.xl"
        if exchange:
            reference = pcap_samples(work, files, fetch)
            for filename in [*reference["identicalOutputs"], "mixed.pcapng"]:
                script.append(f"cp /{filename} {filename} || failed input-{filename}")
        name = f"test-{i}"
        target = work / name
        options = ["--target", "linux_x64", "--extlibs", package.parent]
        require_typed_catches(source)
        subprocess.run([XL, "check", source, *options], cwd=work, env=env, check=True, timeout=240)
        subprocess.run([XL, "build", source, *options, "--cc", "clang", "-O0",
                        "--object-cache", work / "cache", "-o", target],
                       cwd=work, env=env, check=True, timeout=1200)
        elf = target.read_bytes()
        if elf[:6] != b"\x7fELF\x02\x01" or elf[18:20] != b"\x3e\x00":
            raise ValueError(f"Not Linux x64 ELF: {target}")
        files[name] = elf
        # Compare raw stdout in the guest. Serial-console newline conversion must
        # not turn failed output checks into successful ones.
        loopback = package.name == "ntp" and source.name == "loopback.xl"
        if package.name == "canbus" and source.name == "demo.xl":
            script.append(GATEWAY)
        if loopback:
            script.append(BEFORE)
        if package.name == "prometheus":
            from core_prometheus_linux import command
            script.append(command(name, source))
        else:
            script.append(f"/{name}{args} >current 2>&1 || failed {name}")
        if loopback:
            script.append(AFTER)
        if expected:
            files[f"expected-{i}"] = expected.encode("utf-8")
            script.append(f"cmp current /expected-{i} || failed {name}")
        else:
            script.append(f"test ! -s current || failed {name}")
        if package.name == "pkg.math" and source.name == "comparison.xl":
            script.extend(["echo BEGIN-MATH-CSV", "cat linux.csv || failed math", "echo", "echo END-MATH-CSV"])
        if package.name == "dataframe" and source.name == "dataframe_delimited.xl":
            script.append("cmp /expected.tsv actual.tsv || failed output-tsv")
        if package.name == "pptx":
            from core_pptx_linux import dump
            dump(script, source.stem)
        if exchange:
            # Compare to the original fixtures, not the working copies.
            for filename in reference["identicalOutputs"]:
                script.append(f"cmp /{filename} linux-{filename} || failed output-{filename}")
        script.append(f"echo PASSED-{i}")
        base = work if source.is_relative_to(work) else ROOT
        tests.append({"source": source.relative_to(base).as_posix(), "sha256": sha(source),
                      "elfSha256": sha(target), "stdoutSha256": hashlib.sha256(expected.encode()).hexdigest()})
        print(f"BUILT {source.name}", flush=True)
    if package.name == "canbus":
        script.append(STOP)
    if package.name == "nsq":
        from core_nsq_linux import STOP
        script.append(STOP)
    script.extend(["echo ALL-PASSED", "poweroff -f", ""])
    files["test-init"] = "\n".join(script).encode("ascii")
    if package.name == "pcap" and not reference:
        raise RuntimeError("Missing pcap exchange fixture")
    return tests, files, reference


def run(work, qemu, tests, files):
    log = work / "serial.log"
    try:
        initrd(work, files, work)
        # Large suites keep both the initrd and the unpacked executables in
        # guest memory during boot. Leave room for the kernel and test process.
        image_mib = ((work / "guest.img").stat().st_size + (1 << 20) - 1) >> 20
        ram = max(1024, 512 + 2 * image_mib)
        print(f"Linux guest: {image_mib} MiB initrd, {ram} MiB RAM", flush=True)
        with start(work, qemu, work, None, ram) as (proc, _):
            try:
                proc.wait(timeout=max(600, 60 * len(tests)))
            except subprocess.TimeoutExpired as exc:
                # The caller removes the whole workspace on failure.
                tail = log.read_bytes()[-1200:] if log.exists() else b""
                raise RuntimeError(f"Linux guest timed out, last serial output: {tail!r}") from exc
    finally:
        (work / "guest.img").unlink(missing_ok=True)
    lines = log.read_text(encoding="utf-8", errors="replace").splitlines()
    expected = [f"PASSED-{i}" for i in range(len(tests))] + ["ALL-PASSED"]
    if proc.returncode or [line for line in lines if line.startswith(("PASSED-", "ALL-", "FAILED"))] != expected:
        raise RuntimeError(f"Linux execution failed in {log}: {lines[-20:]}")
    return sha(log)


def math_reference(work):
    from check_pkg_math_extlib import compare, samples
    # The fixture writes ASCII without a trailing newline. Recover rows from
    # the serial console, ignoring only the guest's LF to CRLF conversion.
    lines = (work / "serial.log").read_bytes().replace(b"\r\n", b"\n").split(b"\n")
    start, end = b"BEGIN-MATH-CSV", b"END-MATH-CSV"
    if lines.count(start) != 1 or lines.count(end) != 1 or lines.index(start) >= lines.index(end):
        raise RuntimeError("Missing or ambiguous Linux reference output")
    rows = lines[lines.index(start) + 1:lines.index(end)]
    inputs = samples()
    if len(rows) != len(inputs) or any(not row or b"\r" in row for row in rows):
        raise ValueError("Unexpected Linux reference row count or encoding")
    (work / "linux.csv").write_bytes(b"\n".join(rows))
    return {"inputs": len(inputs), "inputsSha256": sha(work / "inputs.json"),
            "results": compare(work, inputs, "linux")}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name", choices=("vectordb", "embeddings", "dataframe", "pkg.math", "pcap", "nsq", "pptx", "prometheus", "ntp", "canbus"))
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--fetch", action="store_true", help="Fetch pinned verification inputs for pcap, nsq, ntp or pptx")
    parser.add_argument("--vm", type=Path, default=Path("D:/linux"))
    parser.add_argument("--seven", type=Path, default=Path("C:/Program Files/7-Zip/7z.exe"))
    args = parser.parse_args()
    base = args.work.resolve()
    if not WINDOWS or base.is_relative_to(ROOT):
        parser.error("Run on Windows with a work directory outside the repository")
    base.mkdir(parents=True, exist_ok=True)
    receipt = verify_in_temp(args, base)
    print(receipt, flush=True)


@contextmanager
def guest_workspace(base, name):
    temporary = tempfile.TemporaryDirectory(prefix=f".{name}-linux_x64-", dir=base)
    try:
        yield temporary.name
    finally:
        # A compiler child may briefly hold the guest's working directory
        # after its parent stops. Retry only Windows sharing and removal errors.
        for attempt in range(21):
            try:
                temporary.cleanup()
                break
            except OSError as exc:
                if getattr(exc, "winerror", None) not in (5, 32, 145) or attempt == 20:
                    raise
                time.sleep(0.25)


def verify_in_temp(args, base):
    with guest_workspace(base, args.name) as folder:
        work = Path(folder).resolve()
        if work.parent != base:
            raise RuntimeError("Unexpected Linux verification directory")
        print(work, flush=True)
        report = verify_linux(args, work)
        receipt = base / (work.name[1:] + ".json")
    if work.exists():
        raise RuntimeError("Linux verification directory remains")
    report["scratchRemoved"] = True
    with receipt.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(report, stream, indent=2)
        stream.write("\n")
    print(f"Verified {len(report['tests'])} Linux AOT cases for {args.name}")
    return receipt


def verify_linux(args, work):
    compiler = compiler_identity()
    builders = {name: sha(ROOT / "tools" / name) for name in (
        "check_core_extlibs.py", "check_ml_extlibs.py",
        "core_linux_guest.py", "core_device_guest.py")}
    builders["check_core_linux_aot.py"] = sha(Path(__file__))
    if args.name == "canbus":
        for name in ("core_canbus_linux.py", "check_canbus_extlib.py"):
            builders[name] = sha(ROOT / "tools" / name)
    if args.name == "ntp":
        for name in ("core_ntp_linux.py", "fixtures/ntp_peer.c", "check_ntp_extlib.py", "check_canbus_extlib.py"):
            builders[name] = sha(ROOT / "tools" / name)
    if args.name in ("embeddings", "vectordb"):
        builder = f"check_{args.name}_extlib.py"
        builders[builder] = sha(ROOT / "tools" / builder)
    if args.name == "dataframe":
        for name in ("check_dataframe_extlib.py", "fixtures/dataframe_delimited.xl"):
            builders[name] = sha(ROOT / "tools" / name)
    if args.name == "pkg.math":
        builders["check_pkg_math_extlib.py"] = sha(ROOT / "tools/check_pkg_math_extlib.py")
    if args.name == "pcap":
        builders["check_pcap_extlib.py"] = sha(ROOT / "tools/check_pcap_extlib.py")
    if args.name == "nsq":
        builders["core_nsq_linux.py"] = sha(ROOT / "tools/core_nsq_linux.py")
    if args.name == "prometheus":
        for name in ("core_prometheus_linux.py", "check_prometheus_extlib.py"):
            builders[name] = sha(ROOT / "tools" / name)
    if args.name == "pptx":
        for name in ("core_pptx_linux.py", "check_pptx_extlib.py"):
            builders[name] = sha(ROOT / "tools" / name)
    qemu, guest = prepare_guest(work, args.vm.resolve(), args.seven.resolve())
    guest["clangSha256"] = sha(CLANG)
    if args.name == "ntp":
        from core_ntp_linux import kernel
        kernel(work, guest, args.fetch)
    package, sources = stage(work, args.name)
    runtime = {}
    dependencies = {"dataframe": ("csv",), "pptx": ("zip", "_libzip", "_zlib")}
    for name in dependencies.get(args.name, ()):
        # Only SDK sources are needed. Cross builds use an explicit isolated package path.
        dependency = XL.parent / "extlibs" / name
        runtime[name] = tree(dependency)
        copied = shutil.copytree(dependency, package.parent / name)
        if tree(copied) != runtime[name]:
            raise ValueError(f"{name} runtime sources changed during staging")
    tests, files, reference = prepare(work, package, args.fetch)
    if args.name == "canbus":
        from core_canbus_linux import kernel_metadata, traffic
        kernel_metadata(work, guest)
    log_hash = run(work, qemu, tests, files)
    if args.name == "canbus":
        reference["observed"] = traffic(work / "serial.log")
    if args.name == "pptx":
        from core_pptx_linux import verify_files
        reference = verify_files(work, args.fetch)
    if args.name == "pkg.math":
        reference = math_reference(work)
    if args.name == "nsq":
        from core_nsq_linux import read_stats
        reference["stats"] = read_stats(work / "serial.log")
    if compiler_identity() != compiler or any(tree(PACKAGES / k) != v for k, v in sources.items()):
        raise RuntimeError("Bindings or compiler changed during verification")
    checker = Path(__file__)
    if any(sha(checker if name == checker.name else ROOT / "tools" / name) != expected
           for name, expected in builders.items()):
        raise RuntimeError("Verification tools changed during verification")
    if any(tree(XL.parent / "extlibs" / k) != v for k, v in runtime.items()):
        raise RuntimeError("Runtime dependency changed during verification")
    report = {"name": args.name, "platform": "linux_x64", "host": "win_x64", "compiler": compiler,
              "installed": False, "sources": sources[args.name], "tests": tests, "guest": guest,
              "dependencies": {k: v for k, v in sources.items() if k != args.name},
              "builders": builders, "serialSha256": log_hash,
              "checks": ["check", "AOT", "Linux ELF x86-64", "guest exit status and byte-exact output"]}
    if reference:
        report["reference"] = reference
    if args.name == "canbus":
        report["checks"].extend(["direct Linux SocketCAN on vcan0 and vcan1 before starting socketcand",
                                 "classic and CAN FD data, masked and exact ID filters, receive timeout recovery",
                                 "candump and cansend: 17 direct frames and 8 via socketcand on guest loopback"])
    if args.name == "vectordb":
        report["checks"].append("72 dot products vs Python fsum and 96 cosines vs 80-digit Decimal")
    if args.name == "embeddings":
        report["checks"].append("36 cancellation and 96 near-endpoint word cosines vs 200-digit Decimal")
    if args.name == "ntp":
        report["checks"].append("Linux IPv4 and IPv6 UDP loopback, 11 scenarios, 512 time vectors and 256 source sets")
    if args.name == "nsq":
        report["checks"].append("isolated Linux loopback nsqd, bounded in-flight messages and per-channel stats")
    if args.name == "dataframe":
        report["runtimeDependencies"] = runtime
        report["checks"].append("Python CSV input and exact TSV bytes on Linux with SDK csv sources")
        report["checks"].append("row and time range windows compared with independent Python slices and intervals")
    if args.name == "pptx":
        report["runtimeDependencySha256"] = {
            key: hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()
            for key, value in runtime.items()
        }
        report["checks"].append("Linux PPTX files via serial, XML schema, notes and table editing on the host")
    if args.name == "pcap":
        report["checks"].append("dpkt captures, mixed sections and six byte-exact Linux PCAP and PCAPNG rewrites")
    if args.name == "pkg.math":
        report["checks"].append("Linux statistical and vector results vs Python fsum, statistics, hypot and dist")
    if args.name == "prometheus":
        report["checks"].append("Linux HTTP scrapes in both text formats before and after update, 503, windows and scale")
    return report


if __name__ == "__main__":
    main()
