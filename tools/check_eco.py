"""Offline release gate. Link results are not device execution evidence."""
import argparse
import concurrent.futures
import datetime
import html
import json
import os
from pathlib import Path
import platform
import subprocess
import tempfile
import time

from check_cross import NATIVE, check_binary
from eco_inventory import ROOT, TARGETS, probe_identity, read, sha
from eco_packages import DEFAULT, make_lock
from runtime_layout import runtime_directory


CASES = (("app", "APP_SERVICES_OK"), ("host", "APP_HOST_OK"), ("portable", "PORTABLE_PACKAGES_OK"))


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
        for name in ("clipboard", "com", "yaml"):
            check("import " + name, "unsupported on " + target)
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


def run_target(xl, work, target, lock, runner, environment=None):
    work.mkdir(exist_ok=True, parents=True)
    source = ROOT / "test/eco"
    row = dict(target=target, backend="clang", tests={}, diagnostics=diagnostics(xl, target, work))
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
        if case == "portable":
            selected = {p["name"]: p for p in data["packages"]}
            if set(selected) != set(lock["packages"]):
                raise ValueError(f"wrong dependency graph {list(selected)}")
            for name, pkg in selected.items():
                if Path(pkg["dir"]).resolve() != (xl.parent / "toolchains/packages/common" / name).resolve():
                    raise ValueError(f"non-portable fallback {pkg}")
                if pkg["version"] != lock["packages"][name]["version"]:
                    raise ValueError(f"wrong package version {pkg}")
        test = dict(level="L3", seconds=round(time.monotonic() - start, 2), artifact=sha(output),
                    source=sha(source / (case + ".xl")), triple=data["triple"], api=data["apiLevel"])
        row["tests"][case] = test
        if target == NATIVE or (runner and target == "linux_x64"):
            cmd = [output] if target == NATIVE else [*runner, output]
            invoke(cmd, work, marker=marker)
            test.update(level="L5", behavior=marker, environment=platform.platform() if target == NATIVE else environment or Path(runner[0]).name)
        print(target, case, test["level"], test["seconds"], flush=True)
    return row


def dashboard(report, inventory, dest):
    esc = html.escape
    head = "<!doctype html><meta charset=utf-8><title>xlang 兼容性</title><style>body{font:16px system-ui;margin:4% auto;width:92%;color:#163444}table{border-collapse:collapse;width:100%}td,th{padding:8px;text-align:left;border-bottom:1px solid #dce6ea}th{background:#eef5fa;position:sticky;top:0}b{color:#06745d}input{padding:10px;width:38%}small{color:#657b89}</style>"
    lines = [head, "<h1>xlang 跨平台兼容性</h1>", esc(report["date"]),
             "<p>L1 导入检查　L2 编译　L3 链接　L4 运行　L5 指定行为通过。空白表示未测。</p>"]
    for row in report["matrix"]:
        tests = " · ".join(k + " " + v["level"] for k, v in row["tests"].items())
        lines.append(f'<p><b>{esc(row["target"])} {row["backend"]}</b>　{esc(tests)}</p>')
    globals_status = "通过" if report.get("hostZipGlobals") == "passed" else "本轮未纳入"
    lines.append(f"<p>app 检查默认目录，host 检查自定义服务，portable 检查函数内的读写与格式转换。"
                 f"宿主 ZIP 全局对象退出检查为{globals_status}。</p>")
    if inventory:
        lines.append("<p>missing 未安装目标包　unsupported 当前目标无实现　failed 导入失败。悬停查看原始诊断。</p>")
        lines += [f'<h2>安装检查 · {len(inventory["packages"])} 个包</h2>',
                  '<input placeholder="筛选包、依赖或平台" oninput="for(const r of document.querySelectorAll(\'tbody tr\'))r.hidden=!r.textContent.toLowerCase().includes(this.value.toLowerCase())">',
                  "<table><thead><tr><th>包<th>版本<th>本机 TCC<th>Windows<th>Linux<th>Android<th>依赖与迁移</tr></thead><tbody>"]
        for name, p in inventory["packages"].items():
            cells = []
            for t in ("native", *TARGETS):
                evidence = p["evidence"][t]
                state = evidence["state"]
                if state == "untested":
                    state = ""
                cells.append(f'<td title="{esc(evidence.get("diagnostic",""))}">{esc(state)}')
            desc = p.get("dependencyError") or ", ".join(p.get("closure", []))
            lines.append(f'<tr><td>{esc(name)}<td>{esc(p["version"])}' + "".join(cells) + "<td>" + esc(desc))
        lines.append("</tbody></table>")
        lines.append(f'<h2>标准库 · {len(inventory["stdlib"])} 条登记</h2><table><thead><tr><th>种类<th>签名<th>能力<th>原生符号</tr></thead><tbody>')
        for p in inventory["stdlib"]:
            lines.append("<tr><td>" + "<td>".join(esc(s) for s in (p["kind"], p["signature"], p["capability"], ", ".join(p["symbols"]))))
        lines.append("</tbody></table>")
    dest.write_text("\n".join(lines), encoding="utf8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=runtime_directory(ROOT))
    parser.add_argument("--out", type=Path, default=ROOT / "build/eco/gate")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--inventory", type=Path)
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
    rng += [common / "unavailable.json", ROOT / "test/eco/app.xl", ROOT / "test/eco/portable.xl",
            ROOT / "test/eco/host.xl", ROOT / "test/eco/host.c"]
    hashes = {f.name: sha(f) for f in rng}
    matrix = []
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        row = dict(target=NATIVE, backend="tcc", tests={})
        for case, marker in CASES:
            invoke([xl, "run", ROOT / f"test/eco/{case}.xl"], Path(tmp), marker=marker)
            row["tests"][case] = dict(level="L5", behavior=marker, environment=platform.platform())
        matrix.append(row)
        cache = check_cache(xl, Path(tmp))
        if args.require_zip_globals:
            folder = Path(tmp)
            case = common / "zip/test/global_lifecycle.xl"
            program = folder / ("global.exe" if os.name == "nt" else "global")
            invoke([xl, "build", case, "--target", NATIVE, "--cc", "clang", "-O0", "-o", program], folder)
            invoke([program], folder, marker="zip globals: PASS")
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        matrix.extend(pool.map(lambda t: run_target(xl, base / t, t, lock, args.linux_runner, args.linux_environment), TARGETS))
    if hashes != {f.name: sha(f) for f in rng} or make_lock(common, lock["roots"]) != lock or \
            (inventory and inventory["identity"] != probe_identity(sdk)):
        raise ValueError("SDK changed while testing")
    report = dict(format="xlang-eco-gate-1", date=datetime.date.today().isoformat(),
                  host=platform.platform(), hashes=hashes, matrix=matrix, cacheHitsMisses=cache,
                  hostZipGlobals="passed" if args.require_zip_globals else "untested")
    (base / "gate.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf8")
    dashboard(report, inventory, base / "dashboard.html")
    print("gate passed", base)


if __name__ == "__main__":
    main()
