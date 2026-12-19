"""Run the trusted xlpm SDK release matrix and compare it to the previous run.

Use a fresh output directory. Only local SDK fixtures run on the build host.
Public listings are metadata, never installation or execution instructions.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from datetime import datetime, timezone
from html import escape
import json
import os
from pathlib import Path
import shutil
import subprocess
import time

from check_xlpm_native import ROOT, CORE, TARGETS, qualify, read, sha, write

FORMAT = "xlpm-sdk-check-1"
BINARIES = ("xl.exe", "xlpm.exe", "xlc.dll")


def inventory(sdk, target):
    roots = [sdk/"toolchains"/"targets"/target/"extlibs", sdk/"toolchains/packages/common"]
    if target == "win_x64":
        roots.append(sdk/"extlibs")
    rows = {}
    for root in roots:
        for path in sorted(root.glob("*/xlang.package.json")):
            package = read(path)
            name = package["name"]
            if name in rows or package.get("targets") and target not in package["targets"]:
                continue
            folder = path.parent
            docs = [folder/"README.md", *(folder/"docs").glob("*.md")]
            rows[name] = dict(version=package["version"], abi=package["abiVersion"],
                              documented=any(f.is_file() and f.stat().st_size > 0 for f in docs),
                              manifest=sha(path))
    return rows


def listing(xl, directory, target, env):
    result = subprocess.run([xl, "pm", "search", "--json", "--target", target],
                            cwd=directory, env=env, capture_output=True, timeout=150)
    if result.returncode:
        raise ValueError((result.stdout + result.stderr).decode(errors="replace")[-400:])
    records = json.loads(result.stdout)["data"]
    if not isinstance(records, list):
        raise ValueError("missing public listing")
    versions = {}
    for item in records:
        if item["status"] == "published":
            versions.setdefault(item["name"], []).append(item["version"])
    return {name: sorted(set(items)) for name, items in versions.items()}


def warm_restore(xl, case, target, env):
    # New project, no unpacked files, same cache. Count only byte-verified objects
    # present before the second restore. The locked solver looks here first.
    lock = case/"app.xlp.lock.json"
    graph = read(lock)["targets"][target]
    warm = case/"warm"
    warm.mkdir()
    for name in ("app.xlp", lock.name, "main.xl"):
        shutil.copyfile(case/name, warm/name)
    cache = case/"cache"
    hits = 0
    for node in graph.values():
        obj = cache/"objects"/(node["sha256"]+".xlpkg")
        if obj.is_file() and sha(obj) == node["sha256"]:
            hits += 1
    start = time.monotonic()
    result = subprocess.run([xl, "pm", "restore", "--locked", "--offline", "--target", target],
                            cwd=warm, env=dict(env, XLPM_CACHE=str(cache)), capture_output=True, timeout=1800)
    (case/"warm.log").write_bytes(result.stdout + result.stderr)
    if result.returncode or sha(lock) != sha(warm/lock.name):
        raise ValueError("warm restore failed or changed lock")
    return dict(seconds=round(time.monotonic()-start, 3), hits=hits, requests=len(graph),
                archiveBytes=sum(n["bytes"] for n in graph.values()), downloadedBytes=0)


def exercise(xl, root, target, suite, env, options):
    work = root/target/suite
    row = dict(target=target, suite=suite, seconds={}, restored=False, linked=False,
               ran=False, packages={}, warm=None, tested=[])
    try:
        replay = None
        if options.replay:
            replay = options.replay/target/suite
            if not replay.exists():  # Layout used by check_xlpm_native before the combined report.
                replay = options.replay/("matrix" if suite == "core" else suite)/target
            row["previousLock"] = sha(replay/"app.xlp.lock.json")
        qualify(xl, work, target, suite == "graphics", progress=row["seconds"], environment=env, replay=replay)
        evidence = read(work/"evidence.json")
        graph = read(work/"app.xlp.lock.json")["targets"][target]
        row.update(linked=evidence["linked"], ran=evidence["ran"], artifact=evidence["artifact"],
                   packages={name: graph[name]["version"] for name in evidence["packages"]})
        row["warm"] = warm_restore(xl, work, target, env)
        if target == "linux_x64" and suite == "core" and options.vm:
            from xlpm_linux_guest import run
            run(options.vm.resolve(), work/"app", work/"guest", options.linux_client, options.linux_set)
            guest = read(work/"guest/guest.json")
            if guest["artifact"] != row["artifact"] or not guest["ran"]:
                raise ValueError("Linux guest artifact mismatch")
            row.update(ran=True, guest=guest)
    except Exception as error:
        row["error"] = str(error)[-1500:] or type(error).__name__
    row["restored"] = "install" in row["seconds"]
    if row["ran"] and suite == "core":
        row["tested"] = sorted(CORE)
    work.parent.mkdir(exist_ok=True, parents=True)
    write(work.parent/(suite+".json"), row)
    return row


def summarize(catalog, published, results):
    linked = {k for r in results if r["linked"] for k in r["packages"]}
    tested = {k for r in results for k in r["tested"]}
    warm = [r["warm"] for r in results if r["warm"]]
    return dict(sdk=len(catalog), documented=sum(pkg["documented"] for pkg in catalog.values()),
                listed=len(published) if published is not None else None,
                listedVersions=sum(map(len, published.values())) if published is not None else None,
                linked=len(linked), tested=len(tested), cases=len(results),
                cleanRestores=sum(r["restored"] for r in results), builds=sum(r["linked"] for r in results),
                warmRestores=len(warm), hits=sum(r["hits"] for r in warm),
                requests=sum(r["requests"] for r in warm), archiveBytes=sum(r["archiveBytes"] for r in warm),
                downloadedBytes=sum(r["downloadedBytes"] for r in warm))


def regressions(previous, report):
    if previous["format"] != FORMAT:
        raise ValueError("unsupported previous report")
    lost = []
    for target, prior in previous["targets"].items():
        current = report["targets"].get(target)
        if current is None:
            lost.append(target+" missing")
            continue
        for name, package in prior["sdk"].items():
            if name not in current["sdk"]:
                lost.append(f"{target}/{name} removed from SDK")
            elif package["documented"] and not current["sdk"][name]["documented"]:
                lost.append(f"{target}/{name} documentation lost")
        if prior["published"] is not None and current["published"] is None:
            lost.append(f"{target} registry coverage unknown")
        for old in prior["results"]:
            key = old["suite"]
            new = next((r for r in current["results"] if r["suite"] == key), {})
            for field in ("restored", "linked", "ran", "warm"):
                if old[field] and not new.get(field):
                    lost.append(f"{target}/{key} lost {field}")
            for field in ("packages", "tested"):
                for name in sorted(set(old[field]) - set(new.get(field, []))):
                    lost.append(f"{target}/{key}/{name} lost {field}")
    return lost


def html_report(report):
    def cells(values, tag="td"):
        return "<tr>" + "".join(f"<{tag}>{escape(str(value)) if value is not None else '未知'}</{tag}>"
                                for value in values) + "</tr>"

    def table(header, body):
        return "<div><table><thead>"+cells(header, "th")+"</thead><tbody>"+body+"</tbody></table></div>"

    top, details, warnings = "", "", []
    for target, group in report["targets"].items():
        s = group["summary"]
        top += cells([target, s["sdk"], s["documented"], s["listed"], s["listedVersions"],
                      f'{s["cleanRestores"]}/{s["cases"]}', f'{s["builds"]}/{s["cases"]}',
                      s["linked"], s["tested"], f'{s["hits"]}/{s["requests"]}'])
        rows, sdk, published = group["results"], group["sdk"], group["published"]
        linked = {name: version for r in rows if r["linked"] for name, version in r["packages"].items()}
        tested = {k for r in rows for k in r["tested"]}
        if group.get("registryError"):
            warnings.append(target+" · "+group["registryError"])
        body = ""
        for name in sorted(set(sdk) | set(published or {}) | set(linked), key=str.lower):
            pkg = sdk.get(name, {})
            body += cells([name, pkg.get("version", "—"), "有" if pkg.get("documented") else "—",
                           ", ".join(published.get(name, [])) or "—" if published is not None else None,
                           linked.get(name, "—"), "通过" if name in tested else "—"])
        details += f"<details><summary>{escape(target)} · 逐包记录</summary>"
        details += table(["包名", "SDK 版本", "文档", "公开版本", "已链接版本", "直接行为测试"], body)+"</details>"
    messages = "".join("<li>"+escape(s)+"</li>" for s in report["failures"]+warnings)
    mode = "历史锁回放" if report.get("replay") else "当前 SDK"
    status = mode + (" · 检查失败" if report["failures"] else " · 检查通过")
    return """<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>xlpm · SDK 回归</title>
<style>body{font:16px/1.6 system-ui;margin:4vw auto;padding:0 4vw;max-width:1200px;color:#183244;background:#f4f7f9}
h1{font-size:clamp(23px,3vw,36px);letter-spacing:-.04em}small,summary{color:#126b65;font-weight:650}
div{overflow:auto}table{border-collapse:collapse;white-space:nowrap;text-align:left;width:100%;background:white}
td,th{padding:10px 14px;border-bottom:1px solid #d9e1e5}th{background:#183244;color:white}
details{margin:14px 0;padding:14px;background:white}summary{cursor:pointer}li{color:#983d16;overflow-wrap:anywhere}</style>
<body><small>XLPM　/　SDK 回归　·　""" + escape(report["created"]) + f"</small><h1>{status}</h1>" + table(
        ["目标", "SDK 包", "有文档", "公开包", "公开版本", "冷恢复", "构建", "链接包", "行为实测", "缓存命中"], top
    ) + """<p>文档只统计 SDK 随附的说明。公开目录独立计数，查询失败或跳过时显示未知。
冷恢复、构建按用例计数，缓存命中按第二次锁定恢复前已校验的包对象计数。
行为测试只计直接调用的包，stb_image 仅验证可用性。图形用例只验证链接。横线表示没有对应记录。回放时已链接版本取自旧锁。</p>""" + \
        "<ul>"+messages+"</ul>"+details+"</body></html>"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=ROOT/"release/win_x64")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--target", choices=TARGETS, action="append")
    parser.add_argument("--previous", type=Path)
    parser.add_argument("--replay", type=Path, help="use ONLY trusted SDK archives from a previous run directory")
    parser.add_argument("--jobs", type=int, choices=(1, 2, 3), default=1)
    parser.add_argument("--vm", type=Path)
    parser.add_argument("--linux-client", type=Path)
    parser.add_argument("--linux-set", type=Path)
    registry = parser.add_mutually_exclusive_group()
    registry.add_argument("--skip-registry", action="store_true")
    registry.add_argument("--require-registry", action="store_true")
    options = parser.parse_args()
    targets = list(dict.fromkeys(options.target or TARGETS))
    if bool(options.linux_client) != bool(options.linux_set) or options.linux_client and not options.vm:
        parser.error("--linux-client and --linux-set require each other and --vm")
    if options.vm and "linux_x64" not in targets:
        parser.error("--vm requires the Linux target")
    root, sdk = options.output.resolve(), options.sdk.resolve()
    xl = sdk/"xl.exe"
    previous = read(options.previous) if options.previous else None
    root.mkdir(parents=True, exist_ok=False)
    report = dict(format=FORMAT, created=datetime.now(timezone.utc).isoformat(), replay=bool(options.replay),
                  hashes={name: sha(sdk/name) for name in BINARIES}, targets={}, failures=[])
    env = {k: v for k, v in os.environ.items() if k.upper() not in ("XLPM_TOKEN", "XLANG_PACKAGE_PATH")}
    env["XLPM_CACHE"] = str(root/"metadata")
    for target in targets:
        group = report["targets"][target] = dict(sdk=inventory(sdk, target), published=None, results=[])
        if not options.skip_registry:
            try:
                group["published"] = listing(xl, root, target, env)
            except (OSError, ValueError, KeyError, subprocess.TimeoutExpired) as error:
                group["registryError"] = str(error)
                if options.require_registry:
                    report["failures"].append(target+" registry unavailable")
    with ThreadPoolExecutor(max_workers=options.jobs) as pool:
        cases = [pool.submit(exercise, xl, root, target, suite, env, options)
                 for target in targets for suite in ("core", "graphics")]
        for case in cases:
            row = case.result()
            report["targets"][row["target"]]["results"].append(row)
            if "error" in row:
                report["failures"].append(f'{row["target"]}/{row["suite"]} {row["error"]}')
    for target, group in report["targets"].items():
        group["summary"] = summarize(group["sdk"], group["published"], group["results"])
        print(target, group["summary"], flush=True)
    for name, digest in report["hashes"].items():
        if sha(sdk/name) != digest:
            report["failures"].append(name+" changed during qualification")
    if previous is not None:
        report["baseline"] = sha(options.previous)
        report["failures"].extend(regressions(previous, report))
    write(root/"report.json", report)
    (root/"report.html").write_text(html_report(report), encoding="utf8")
    for failure in report["failures"]:
        print(failure)
    return int(bool(report["failures"]))


if __name__ == "__main__":
    raise SystemExit(main())
