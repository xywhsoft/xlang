"""Offline release gate. Link results are not device execution evidence."""
import argparse
import concurrent.futures
import datetime
import json
import os
from pathlib import Path
import platform
import subprocess
import tempfile
import time

from check_cross import NATIVE, check_binary
from eco_dashboard import dashboard
from eco_inventory import ROOT, TARGETS, closure, import_line, probe_identity, read, sha
from eco_packages import BINDINGS, DEFAULT, GROUPS, make_lock
from runtime_layout import runtime_directory


CASES = (("storage", "APP_STORAGE_OK"), ("download", "DOWNLOAD_OK"), ("transfer", "TRANSFER_OK"),
         ("appdb", "APPDB_OK"),
         ("identity", "IDENTITY_OK"), ("mail", "MAIL_OK"), ("dispatch", "DISPATCH_OK"),
         ("servers", "SERVERS_OK"), ("transport", "TRANSPORT_OK"), ("agents", "AGENTS_OK"),
         ("network", "NETWORK_OK"), ("wire", "WIRE_OK"), ("services", "SERVICES_OK"), ("feed", "FEED_OK"),
         ("app", "APP_SERVICES_OK"), ("host", "APP_HOST_OK"), ("stdlib", "STDLIB_OK"),
         ("portable", "PORTABLE_PACKAGES_OK"), ("markup", "MARKUP_OK"), ("media", "MEDIA_OK"),
         ("http", "HTTP_OK"), ("utility", "UTILITY_OK"), ("archive", "ARCHIVE_OK"))


def test_graph(lock):
    # A lock includes transitive private packages. Require each suite to
    # resolve exactly its own closure, even when the rest is installed.
    records = {name: dict(row, abiVersion=row["abi"]) for name, row in lock["packages"].items()}
    graph = {case: set(closure(records, roots)) for case, roots in GROUPS.items()}
    if set(GROUPS) - dict(CASES).keys() or {n for group in GROUPS.values() for n in group} != set(lock["roots"]):
        raise ValueError("not every public package has a behavior fixture")
    if set.union(*graph.values()) != set(records):
        raise ValueError("unreachable locked package")
    return graph


def validate_graph(plan, case, graph, lock, sdk):
    selected = {p["name"]: p for p in plan["packages"]}
    if len(selected) != len(plan["packages"]) or set(selected) != graph.get(case, set()):
        raise ValueError(f"{case} resolved the wrong package graph {list(selected)}")
    for name, pkg in selected.items():
        expected = lock["packages"][name]
        if Path(pkg["dir"]).resolve() != (sdk / "toolchains/packages/common" / name).resolve():
            raise ValueError(f"non-portable fallback {pkg}")
        if (pkg["version"], pkg["abiVersion"]) != (expected["version"], expected["abi"]):
            raise ValueError(f"wrong version or ABI for {name}")
        if set(pkg["dependencies"]) != {d["name"] for d in expected["dependencies"]}:
            raise ValueError(f"wrong dependency edges for {name}")


def invoke(argv, work, reject=None, marker=None):
    result = subprocess.run(argv, cwd=work, capture_output=True, timeout=900,
                            env={**os.environ, "XLANG_SDK_ROOT": str(work / "unregistered")})
    text = (result.stdout + result.stderr).decode("utf8", "replace")
    if reject:
        if not result.returncode or reject not in text:
            raise RuntimeError(f"expected {reject} from {argv}, got {result.returncode}\n{text[:1600]}")
    elif result.returncode or (marker and marker not in text):
        raise RuntimeError(f"failed {argv} with {result.returncode}\n{text[:1600]}")
    return text


def diagnostics(xl, target, work):
    opts = ["--target", target, "--cc", "clang"]
    invoke([xl, "sdk", "doctor", "--target", target], work)
    usage = invoke([xl, "--help"], work)
    command = "pm" if "xl pm explain" in usage else "pkg"
    invoke([xl, command, "explain", "sqlite", *opts], work, marker="sqlite")
    invoke([xl, command, "explain", "xws-client", *opts], work, marker="xws-client")
    invoke([xl, command, "explain", "bad--name", *opts], work, reject="explain <package>")
    source = work / "diagnostic.xl"

    def check(text, expected=None, extra=()):
        source.write_text(text + "\n", encoding="utf8")
        return invoke([xl, "check", source, *opts, *extra], work, reject=expected)

    check('println(tcc.run("int main(){return 0;}"))', "XL_HAS_EMBEDDED_TCC")
    check("auto ctx = TccContext()", "embedded compiler")
    check("import xlang.compiler", "embedded compiler")
    check('#ifdef XL_HAS_EMBEDDED_TCC\n#error "unexpected TCC"\n#end\n#ifndef XL_BACKEND_CLANG\n#error "missing Clang"\n#end\nprintln(1)')
    check("#define XL_HAS_EMBEDDED_TCC 1", "reserved")
    empty = work / "empty"
    empty.mkdir(exist_ok=True)
    check("import sqlite", "cannot resolve import", ["--extlibs", empty])
    if target != "win_x64":
        for name in ("clipboard", "com", "yaml", "freetype"):
            manifest = xl.parent / "toolchains/targets" / target / "extlibs" / name / "xlang.package.json"
            check("import " + name, None if manifest.is_file() else "unsupported on " + target)
        check("import clipboard", "Win32", ["--extlibs", xl.parent / "extlibs"])
    if target == "android_arm64":
        check("import xge", "requires Android API 24", ["--api-level", "23"])
        check('process.open("file")', "app.openUri")
    check("import sqlite\nprintln(sqlite.version())")
    return "passed"


def check_cache(xl, work):
    source = work / "cache.xl"
    source.write_text('import crc32\nassert crc32.checksum("123456789")==3421780262\nprintln("CRC_OK")\n',
                      encoding="utf8")
    cache = work / "native"
    flags = ["--target", NATIVE, "--cc", "clang", "-O0"]
    invoke([xl, "check", source, *flags, "--check-native"], work)
    binary = work / ("crc.exe" if os.name == "nt" else "crc")
    plan = work / "cache.json"
    observations = []
    for step in range(3):
        invoke([xl, "build", source, *flags, "-o", binary, "--object-cache", cache, "--plan-json", plan], work)
        invoke([binary], work, marker="CRC_OK")
        data = read(plan)
        observations.append([data["cacheHits"], data["cacheMisses"]])
        if step == 1:
            next(p for p in cache.iterdir() if p.is_file()).write_bytes(b"damaged")
        binary.unlink()
        plan.unlink()
    n = observations[0][1]
    if not n or observations != [[0, n], [n, 0], [n - 1, 1]]:
        raise ValueError(f"wrong cold, warm or damaged cache counts {observations}")
    return observations


def link_individually(xl, work, target, names):
    work.mkdir(exist_ok=True, parents=True)
    linked = []
    for name in names:
        with tempfile.TemporaryDirectory(dir=work) as tmp:
            src = Path(tmp, "probe.xl")
            src.write_text(import_line(name) + "println(1)\n", encoding="utf8")
            invoke([xl, "check", src, "--cc", "clang", "--target", target, "--check-native", "-O0"], Path(tmp))
            linked.append(name)
            print(target, "independent link", name, flush=True)
    return linked


def run_target(xl, work, target, lock, runner, environment=None, isolate=()):
    work.mkdir(exist_ok=True, parents=True)
    source = ROOT / "test/eco"
    graph = test_graph(lock)
    row = dict(target=target, backend="clang", tests={}, diagnostics=diagnostics(xl, target, work),
               independentLinks=link_individually(xl, work, target, isolate))
    for case, marker in CASES:
        output = work / (case + {"win_x64": ".exe", "linux_x64": "", "android_arm64": ".so"}[target])
        plan = work / (case + ".json")
        flags = ["--target", target, "--cc", "clang", "-O0", "--plan-json", plan]
        if target == "android_arm64":
            flags.append("--activity")
        start = time.monotonic()
        invoke([xl, "build", source / (case + ".xl"), *flags, "-o", output], work)
        check_binary(output, target)
        data = read(plan)
        if data["target"] != target or data["backend"] != "clang":
            raise ValueError("wrong build plan")
        validate_graph(data, case, graph, lock, xl.parent)
        test = dict(level="L3", seconds=round(time.monotonic() - start, 2), artifact=sha(output),
                    source=sha(source / (case + ".xl")), triple=data["triple"], api=data["apiLevel"])
        row["tests"][case] = test
        if target == NATIVE or (runner and target == "linux_x64"):
            cmd = [output] if target == NATIVE else [*runner, output]
            invoke(cmd, work, marker=marker)
            test.update(level="L5", behavior=marker, environment=platform.platform() if target == NATIVE else environment or Path(runner[0]).name)
        print(target, case, test["level"], test["seconds"], flush=True)
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=runtime_directory(ROOT))
    parser.add_argument("--out", type=Path, default=ROOT / "build/eco/gate")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--inventory", type=Path)
    parser.add_argument("--isolate", action="append", default=[], metavar="PACKAGE",
                        help="also link a standalone import of this locked package for each target")
    parser.add_argument("--linux-environment", help="name of the guest or device used by the runner")
    parser.add_argument("--require-zip-globals", action="store_true",
                        help="also require clean exit from the ZIP package global lifecycle test on the host")
    parser.add_argument("--linux-runner", nargs="+", help="trusted runner command accepting the Linux ELF path")
    args = parser.parse_args()
    base = args.out.resolve()
    base.mkdir(parents=True, exist_ok=True)
    sdk = args.sdk.resolve()
    xl = sdk / ("xl.exe" if os.name == "nt" else "xl")
    common = sdk / "toolchains/packages/common"
    lock = read(DEFAULT)
    test_graph(lock)
    if set(args.isolate) - set(lock["roots"]):
        parser.error("--isolate needs a locked public package")
    if make_lock(common, lock["roots"]) != lock or read(common / "portable.lock.json") != lock or \
            read(common / "unavailable.json") != lock["unavailable"]:
        raise ValueError("package drift")
    inventory = read(args.inventory) if args.inventory else None
    if inventory and inventory["probe"] != "installed":
        raise ValueError("candidate probes cannot establish installed coverage")
    if inventory and inventory.get("identity") != probe_identity(sdk):
        raise ValueError("inventory is from a different SDK, rerun eco_inventory.py")
    rng = [xl, sdk / ("xl.dll" if os.name == "nt" else "libxl.so"), sdk / ("xlc.dll" if os.name == "nt" else "libxlc.so"),
           sdk / "toolchains/llvm/bin" / ("clang.exe" if os.name == "nt" else "clang"),
           sdk / "include/__xl_runtime/xrt.h", DEFAULT]
    rng += [common / "unavailable.json", ROOT / "test/eco/host.c",
            ROOT / "lib/bindings/xws-client/examples/loopback_peer.xl"]
    rng += [ROOT / f"test/eco/{case}.xl" for case, _ in CASES]
    hashes = {f.name: sha(f) for f in rng}
    matrix = []
    if inventory:
        for name in lock["roots"]:
            package = inventory["packages"].get(name)
            # TCC defaults to the host SDK. Exercise the same locked bytes as
            # Clang explicitly, retaining the default check for host packages.
            required = ["commonTcc", *TARGETS]
            if name not in BINDINGS:
                required.append("native")
            if not package or any(package["evidence"].get(t, {}).get("state") != "L1" for t in required):
                raise ValueError(f"missing or failed public import {name}")
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        row = dict(target=NATIVE, backend="tcc", tests={})
        for case, marker in CASES:
            sources = ["--extlibs", common] if case in GROUPS else []
            invoke([xl, "run", ROOT / f"test/eco/{case}.xl", *sources], Path(tmp), marker=marker)
            row["tests"][case] = dict(level="L5", behavior=marker, environment=platform.platform(),
                                      packages="common" if sources else "default")
        matrix.append(row)
        cache = check_cache(xl, Path(tmp))
        if args.require_zip_globals:
            folder = Path(tmp)
            case = common / "zip/test/global_lifecycle.xl"
            program = folder / ("global.exe" if os.name == "nt" else "global")
            invoke([xl, "build", case, "--target", NATIVE, "--cc", "clang", "-O0", "-o", program], folder)
            invoke([program], folder, marker="zip globals: PASS")
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        matrix.extend(pool.map(lambda t: run_target(xl, base / t, t, lock, args.linux_runner, args.linux_environment, args.isolate), TARGETS))
    if hashes != {f.name: sha(f) for f in rng} or make_lock(common, lock["roots"]) != lock or \
            (inventory and inventory["identity"] != probe_identity(sdk)):
        raise ValueError("SDK changed while testing")
    report = dict(format="xlang-eco-gate-1", date=datetime.date.today().isoformat(),
                  host=platform.platform(), hashes=hashes, matrix=matrix, cacheHitsMisses=cache, groups=GROUPS,
                  hostZipGlobals="passed" if args.require_zip_globals else "untested")
    (base / "gate.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")
    dashboard(report, inventory, base / "dashboard.html")
    print("gate passed", base)


if __name__ == "__main__":
    main()
