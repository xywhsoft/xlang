"""Compare selected XRT bindings against hand-written C in the same standalone image."""

import argparse
from contextlib import contextmanager
from dataclasses import dataclass, replace
import json
import os
from pathlib import Path, PurePosixPath, PureWindowsPath
import re
import subprocess
from tempfile import TemporaryDirectory
from zipfile import BadZipFile, ZIP_DEFLATED, ZipFile

from check_xhttp_policy import artifacts
from check_xhttp_server_bench import measure_installed, summarize
from check_xrt_package_inputs import BINDINGS, ROOT, digest, read
from eco_packages import XRT_BINDINGS, digest as tree_hash


@dataclass(frozen=True)
class Case:
    source: str
    scenarios: tuple
    reference: str = "reference"
    dependencies: tuple = ()
    additional: tuple = ()

    def programs(self):
        """Keep the original driver first so its input paths stay stable."""
        return (self, *self.additional)


HTTP = ("xhttp", "xhttp-policy", "xhttp-client")
WS = (*HTTP, "xws", "xws-client")
WORKLOAD_VERSION = 18
SUBAGENT_READS = ("subagent-row", "subagent-policy", "subagent-literal", "subagent-reuse")
QUERY_INDEXED = ("reader_flags", "reader_at")
QUERY_SEARCHES = ("reader_index", "reader_value")
QUERY_MATCHES = ("reader_match", "reader_match_bytes")
QUERY_READERS = ("flags_text", "flags", "reader_new", "reader_seek", "reader_refill")

# Scenarios are reviewed together with each program's argument parser. A single
# scenario uses the original two-argument driver (implementation and count).
CASES = {
    "xacme": Case("workload", ("count", "id", "index", "missing")),
    "xcron": Case("workload", ("compile", "match"),
                  additional=(Case("schedule_workload",
                                   ("scheduler_open", "scheduler_named", "scheduler_saved", "scheduler_idle"),
                                   "schedule_reference"),
                              Case("prepared_workload", ("scheduler_prepared", "scheduler_prepare_each"),
                                   "schedule_reference"))),
    "xhttp": Case("query", ("direct", "match", "snapshot", "snapshot_cursor",
                            "snapshot_text", "snapshot_match",
                            "find_fields", "find_index", "find_bytes", "find_value",
                            "buffer", "snapshot_buffer", "clone_buffer", "reuse_buffer",
                            *QUERY_READERS, *QUERY_MATCHES, *QUERY_SEARCHES, *QUERY_INDEXED), "query_reference"),
    "xhttp-client": Case("client_workload", ("open", "open-tls", "stats", "scoped", "scoped-tls"), "client_reference", HTTP[:-1]),
    "xhttp-policy": Case("guard_workload", ("replay", "cache"), "guard_reference", ("xhttp",)),
    "xhttp-server": Case("retained_workload", ("state", "retain", "status"), "retained_reference", ("xhttp",),
                         additional=(Case("index_workload",
                                          ("lifecycle", "validate", "miss", "lookup", "probe", "capture",
                                           "matches", "visit", "dispatch", "methods", "template", "invalid",
                                           "compare-methods", "named", "nested", "copied", "scoped", "into"),
                                          "index_reference", ("xhttp",)),
                                     Case("relay_workload", ("publish", "occupied", "local-publish", "local-occupied"),
                                          "relay_reference", ("xhttp",)))),
    "ximap": Case("wire", ("reply", "buffer"), dependencies=("xmail",)),
    "xjwt": Case("workload", ("verify", "header")),
    "xllm": Case("workload", ("text", "message", "messageReset", "messageResetText")),
    "xllm-session": Case("workload", ("state", "stateBuffer", "configOwner", "configReset"), dependencies=("xllm",)),
    "xmail": Case("message", ("inspect", "lookup", "info", "header-info", "multipart", "multipart-info", "part-info",
                              "header-into", "part-into")),
    "xmqtt": Case("compat", ("header", "publish", "payload", "payload_range", "payload_into", "reuse", "buffer", "buffer_size",
                             "prefix_range", "prefix_into"),
                  "compat_reference"),
    "xoauth2": Case("workload", ("defaults", "client", "configure")),
    "xpop3": Case("wire", ("reply", "buffer"), dependencies=("xmail",)),
    "xredis": Case("command", ("size", "write")),
    "xrpc": Case("encode", ("size", "write")),
    "xrudp": Case("wire", ("decode", "encode")),
    "xsmtp": Case("wire", ("reply", "buffer"), dependencies=("xmail",)),
    "xssh": Case("wire", ("read", "buffer")),
    "xtp": Case("workload", ("table", "decode"), dependencies=("xws", "xrudp")),
    "xwork": Case("workload", ("snapshot-row", "snapshot-value", *SUBAGENT_READS),
                  dependencies=(*HTTP, "xllm", "xllm-session")),
    "xws": Case("close_workload", ("snapshot", "visit", "reuse"), "payload_reference", (*HTTP, "xws-client")),
    "xws-client": Case("writer_workload", ("writer",), "writer_reference", WS[:-1],
                       additional=(Case("handshake_workload", ("protocol", "protocol_copy"),
                                        "handshake_reference", WS[:-1]),)),
    "xws-group": Case("result_workload", ("callback", "status", "reuse", "batch"), dependencies=WS),
    "xws-server": Case("route_workload", ("empty", "dispatch", "dispatch_copy"),
                       dependencies=("xhttp", "xhttp-server", "xws"),
                       additional=(Case("preview_workload", ("present", "inspect", "snapshot", "protocol", "protocol_copy"),
                                        dependencies=("xhttp", "xhttp-server", "xws")),)),
}


def workload_catalog(version):
    """Select the scenario list recorded with each set of raw samples."""
    if type(version) is not int or not 1 <= version <= WORKLOAD_VERSION:
        raise ValueError(f"unknown XRT workload version {version}")
    catalog = CASES.copy()
    if version < 18:
        server = catalog["xhttp-server"]
        index, _ = server.additional
        catalog["xhttp-server"] = replace(server, additional=(index,))
    if version < 17:
        server = catalog["xhttp-server"]
        index, = server.additional
        older = replace(index, scenarios=tuple(name for name in index.scenarios if name != "into"))
        catalog["xhttp-server"] = replace(server, additional=(older,))
    if version < 16:
        mail = catalog["xmail"]
        catalog["xmail"] = replace(mail, scenarios=tuple(k for k in mail.scenarios if k != "part-into"))
    if version < 15:
        for key, added in (("xmail", ("header-into",)), ("xmqtt", ("prefix_range", "prefix_into"))):
            case = catalog[key]
            catalog[key] = replace(case, scenarios=tuple(s for s in case.scenarios if s not in added))
    if version < 14:
        server = catalog["xhttp-server"]
        index, = server.additional
        older = replace(index, scenarios=tuple(name for name in index.scenarios if name != "scoped"))
        catalog["xhttp-server"] = replace(server, additional=(older,))
    if version < 13:
        catalog["xwork"] = replace(catalog["xwork"], scenarios=("snapshot-row", "snapshot-value"))
    if version < 12:
        query = catalog["xhttp"]
        catalog["xhttp"] = replace(query, scenarios=tuple(s for s in query.scenarios if s not in QUERY_INDEXED))
    if version < 11:
        query = catalog["xhttp"]
        catalog["xhttp"] = replace(query, scenarios=tuple(s for s in query.scenarios if s not in QUERY_SEARCHES))
    if version < 10:
        catalog["xhttp-server"] = replace(catalog["xhttp-server"], additional=())
    if version < 8:
        catalog["xcron"] = replace(CASES["xcron"], additional=())
    elif version == 8:
        cron = catalog["xcron"]
        catalog["xcron"] = replace(cron, additional=cron.additional[:1])
    if version < 7:
        catalog["xhttp-client"] = replace(CASES["xhttp-client"], scenarios=("open", "open-tls", "stats"))
    if version < 6:
        query = catalog["xhttp"]
        catalog["xhttp"] = replace(query, scenarios=tuple(s for s in query.scenarios if s not in QUERY_MATCHES))
    if version < 5:
        for key in ("xws-client", "xws-server"):
            catalog[key] = replace(catalog[key], additional=())
    if version < 4:
        query = catalog["xhttp"]
        catalog["xhttp"] = replace(query, scenarios=tuple(s for s in query.scenarios if s not in QUERY_READERS))
    if version < 3:
        catalog["xacme"] = replace(CASES["xacme"], scenarios=("count", "id"))
        catalog["xhttp-server"] = replace(catalog["xhttp-server"], scenarios=("state", "retain"))
    if version == 1:
        catalog["xllm-session"] = replace(CASES["xllm-session"], scenarios=("state", "configOwner"))
    return catalog


def selection(names, linkage):
    if set(CASES) != set(XRT_BINDINGS):
        raise ValueError("update the XRT benchmark selection")
    chosen = list(names or CASES)
    if len(set(chosen)) != len(chosen) or set(chosen) - CASES.keys():
        raise ValueError("select distinct XRT packages")
    if linkage not in ("both", "static", "dynamic"):
        raise ValueError("invalid benchmark linkage")
    modes = ("static", "dynamic") if linkage == "both" else (linkage,)
    return [(name, mode) for name in sorted(chosen)
            for mode in (("resident",) if name == "xacme" else modes)]


def recorded_windows(locations):
    return isinstance(locations[0][0], PureWindowsPath) if locations else os.name == "nt"


def toolchain(xl, locations=()):
    libraries = ("xlc.dll", "xl.dll") if recorded_windows(locations) else ("libxlc.so", "libxl.so")
    return {name: digest(xl.parent / name) for name in (xl.name, *libraries, "include/xrt.h")}


def replay_locations(recorded_roots, sdk):
    """Map archived paths without requiring the original checkout or SDK to exist."""
    if recorded_roots is None:
        return ()
    # Keep the original path grammar even when the records are reviewed on another OS.
    flavor = PureWindowsPath if PureWindowsPath(recorded_roots[0]).is_absolute() else PurePosixPath
    repo, kit = map(flavor, recorded_roots)
    if repo == kit or any(not p.is_absolute() or ".." in p.parts for p in (repo, kit)):
        raise ValueError("recorded roots must be distinct absolute paths without '..'")
    # An installed SDK can live inside the source tree. Match the longer prefix first.
    return sorted(((repo, ROOT.resolve()), (kit, sdk.resolve())),
                  key=lambda item: len(item[0].parts), reverse=True)


def input_path(path, locations):
    if not locations:
        return Path(path).resolve()
    path = type(locations[0][0])(path)
    if not path.is_absolute():
        raise ValueError(f"expected absolute recorded input: {path}")
    for recorded, current in locations:
        if path.is_relative_to(recorded):
            relative = path.relative_to(recorded)
            if os.name == "nt" and any("\\" in part or ":" in part for part in relative.parts):
                raise ValueError(f"benchmark input escapes its recorded root: {path}")
            candidate = current.joinpath(*relative.parts).resolve()
            if ".." in relative.parts or not candidate.is_relative_to(current):
                raise ValueError(f"benchmark input escapes its recorded root: {path}")
            return candidate
    # A system header outside the recorded roots is not a local file.
    return path


def verify_sources(inputs, packages, name, case, source, reference, mode, *, archived=False, locations=()):
    proof = read(inputs)
    if not proof["complete"] or proof.get("XLANG_PACKAGE_PATH"):
        raise ValueError("incomplete or overridden benchmark inputs")
    files = {}
    for row in proof["files"]:
        path = input_path(row["path"], locations)
        stamp = row["sha256"].lower()
        if path in files and files[path] != stamp:
            raise ValueError(f"conflicting benchmark input: {path}")
        files[path] = stamp
    required = {source, reference}
    required.update(packages / peer / "xlang.package.json" for peer in (*case.dependencies, name))
    if name == "xacme":
        required.add(packages / "xacme/upstream/xacme_decl.h")
    # Include local helper modules and C headers, even when outside this benchmark directory.
    required.update(path for path in files if path.is_relative_to(ROOT) and path.suffix in (".xl", ".c", ".h"))
    for path in required:
        if files.get(path) != digest(path):
            raise ValueError(f"missing or changed benchmark input: {path}")
    # Live builds and legacy replays include local copies. Archived records
    # still have to match the providers in the original SDK.
    if mode != "resident":
        for peer in (*case.dependencies, name):
            provider = artifacts(packages / peer)[mode]
            expected = files.get(provider)
            if expected != digest(provider):
                raise ValueError(f"missing or changed {mode} benchmark provider: {provider}")
            if mode == "dynamic" and not archived:
                local = inputs.parent / provider.name
                if local.is_symlink() or not local.is_file() or digest(local) != expected:
                    raise ValueError(f"missing or changed benchmark library copy: {local}")
    return proof


def verify_pair(folder, image, compiler, mode, pairs, warm, *, scenario_args=None, sample_delay_ms=0, counts=None, archived_image=None):
    """Recompute results from raw stdout before publishing a summary."""
    report = read(folder / "report.json")
    raw = folder / "samples.jsonl"
    # Original reports have no argument trace. New runs identify the scenario
    # even for drivers that only accept the implementation and iteration count.
    recorded = report.get("scenarioArgs")
    if scenario_args is not None or "scenario" in report or "scenarioArgs" in report:
        if (report.get("scenario") != folder.name or recorded not in ([], [folder.name])
                or (scenario_args is not None and scenario_args != recorded)):
            raise ValueError(f"unexpected benchmark scenario at {folder}")
    if (report["linkage"] != mode or report["pairs"] != pairs or report["warm"] != warm
            or report.get("sampleDelayMs", 0) != sample_delay_ms
            or report["compilerSha256"] != compiler or report["imageSha256"] != (archived_image or digest(image))
            or report["inputsSha256"] != digest(folder.parent / "inputs.json")
            or report["samplesSha256"] != digest(raw)
            or report["measurements"] != summarize(raw, pairs, warm, scenario_args=recorded, counts=counts)):
        raise ValueError(f"stale benchmark output at {folder}")
    return report


@contextmanager
def program_records(out, work, program, records, verify_only):
    """Only explicit measurement records cross the temporary build boundary."""
    if records is None:
        yield work
        return
    keys = ["inputs.json"]
    for scenario in program.scenarios:
        keys.extend((f"{scenario}/report.json", f"{scenario}/samples.jsonl"))
    prefix = work.relative_to(out).as_posix() + "/"
    # A replay must not need write access to the evidence directory.
    parent = None if verify_only else Path(records.filename).parent
    with TemporaryDirectory(prefix="driver-", dir=parent) as scratch:
        folder = Path(scratch) / "program"
        if verify_only:
            for key in keys:
                target = folder / key
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(records.read(prefix + key))
        yield folder
        if not verify_only:
            for key in keys:
                records.write(folder / key, prefix + key)


@contextmanager
def measurement_records(out, schema, verify_only):
    if schema < 3:
        yield None
        return
    if verify_only:
        with ZipFile(out / "records.zip") as records:
            yield records
        return
    with TemporaryDirectory(prefix="records-", dir=out.parent) as scratch:
        path = Path(scratch) / "records.zip"
        with ZipFile(path, "x", compression=ZIP_DEFLATED) as records:
            yield records
        out.mkdir()
        path.rename(out / "records.zip")


def measure_program(xl, packages, compiler, work, name, mode, case, pairs, warm, *,
                    verify_only, schema, xhttp_build, sample_delay_ms, allocation_pairs, locations):
    bench = BINDINGS / name / "bench"
    source = bench / (case.source + ".xl")
    ref = bench / (case.reference + ".c")
    peers = () if mode == "resident" else (*case.dependencies, name)
    if not verify_only:
        print(f"Building {name} ({mode}, {case.source})", flush=True)
        measure_installed(xl, work, name, mode, pairs, warm, source=source, reference=ref,
                          peers=peers, scenarios=case.scenarios, xhttp_build=xhttp_build,
                          sample_delay_ms=sample_delay_ms)
    archived = verify_only and schema == 3
    proof = verify_sources(work / "inputs.json", packages, name, case, source, ref, mode,
                           archived=archived, locations=locations)
    image = work / (name + ("-bench.exe" if recorded_windows(locations) else "-bench"))
    artifact = proof["artifact"]
    image_hash = artifact["sha256"].lower()
    if archived:
        # The live image was verified before deletion. Match the original
        # compiler receipt against the scenario reports and run summary.
        flavor = PureWindowsPath if recorded_windows(locations) else PurePosixPath
        if flavor(artifact["path"]).name != image.name or not re.fullmatch("[0-9a-f]{64}", image_hash):
            raise ValueError(f"invalid recorded benchmark image for {name}")
    elif Path(artifact["path"]).resolve() != image.resolve() or image_hash != digest(image):
        raise ValueError(f"benchmark image does not match compiler inputs: {image}")
    cases = {}
    for scenario in case.scenarios:
        folder = work / scenario
        args = [scenario] if len(case.scenarios) > 1 else []
        counts = {} if allocation_pairs is not None else None
        report = verify_pair(folder, image, compiler, mode, pairs, warm,
                             scenario_args=args if schema >= 2 else None, sample_delay_ms=sample_delay_ms,
                             counts=counts, archived_image=image_hash if archived else None)
        if allocation_pairs is not None:
            allocation_pairs[f"{name}/{mode}/{scenario}"] = paired_allocations(counts)
        cases[scenario] = dict(reportSha256=digest(folder / "report.json"), measurements=report["measurements"])
    return dict(sourceSha256=digest(source), referenceSha256=digest(ref), imageSha256=image_hash,
                inputsSha256=digest(work / "inputs.json"), scenarios=cases)


def measure(xl, out, names, linkage, pairs, warm, xhttp_build=None, *,
            verify_only=False, sample_delay_ms=0, allocation_pairs=None, compact=True, recorded_roots=None):
    """Check executables live. Replay compact records against the SDK, sources and raw samples."""
    selected = selection(names, linkage)
    if (out.is_relative_to(xl.parent) or out.is_relative_to((ROOT / "release").resolve())
            or out.is_relative_to(BINDINGS.resolve())):
        raise ValueError("use a fresh benchmark directory outside the SDK and bindings")
    if pairs < 1 or not 1 <= warm <= 1000:
        raise ValueError("use positive pairs and 1 to 1000 warm iterations")
    if type(sample_delay_ms) is not int or not 0 <= sample_delay_ms <= 2147483647:
        raise ValueError("use a nonnegative 32-bit millisecond delay")
    if verify_only and xhttp_build is not None:
        raise ValueError("--xhttp-build is only used when compiling benchmarks")
    if recorded_roots is not None and not verify_only:
        raise ValueError("--recorded-roots requires --verify-only")
    locations = replay_locations(recorded_roots, xl.parent)
    packages = xl.parent / "extlibs"
    chain = toolchain(xl, locations)
    compiler = chain[xl.name]
    installed = tree_hash(packages)
    results = {}
    schema = 3 if compact else 2
    version = WORKLOAD_VERSION
    if verify_only:
        saved = read(out / "report.json")
        schema = saved["schema"]
        if locations and schema != 3:
            raise ValueError("only compact records support --recorded-roots")
        version = saved.get("workloadVersion", 1)
        if (type(schema) is not int or schema not in (1, 2, 3)
                or saved["toolchain"] != chain or saved["extlibsSha256"] != installed
                or saved["pairs"] != pairs or saved["warm"] != warm
                or saved.get("sampleDelayMs", 0) != sample_delay_ms):
            raise ValueError("benchmark SDK or run parameters changed")
        if not isinstance(saved["packages"], dict):
            raise ValueError("invalid benchmark package summary")
        actual = {(key, mode) for key, modes in saved["packages"].items() for mode in modes}
        if set(selected) != actual:
            raise ValueError("benchmark package or linkage selection changed")
    elif compact:
        if out.exists():
            raise FileExistsError(f"benchmark output exists: {out}")
        out.parent.mkdir(parents=True, exist_ok=True)
    else:
        out.mkdir(parents=True)
    if verify_only and schema == 3 and digest(out / "records.zip") != saved["recordsSha256"]:
        raise ValueError("benchmark records archive changed")
    catalog = workload_catalog(version)
    with measurement_records(out, schema, verify_only) as records:
        for name, mode in selected:
            directory = out / name / mode
            programs = catalog[name].programs()
            sources = [program.source for program in programs]
            scenarios = [key for program in programs for key in program.scenarios]
            if len(set(sources)) != len(sources) or len(set(scenarios)) != len(scenarios):
                raise ValueError(f"duplicate benchmark program or scenario for {name}")
            for i, program in enumerate(programs):
                work = directory if i == 0 else directory / "programs" / program.source
                with program_records(out, work, program, records, verify_only) as folder:
                    result = measure_program(xl, packages, compiler, folder, name, mode, program, pairs, warm,
                                             verify_only=verify_only, schema=schema, xhttp_build=xhttp_build,
                                             sample_delay_ms=sample_delay_ms, allocation_pairs=allocation_pairs,
                                             locations=locations)
                if i == 0:
                    primary = result
                    results.setdefault(name, {})[mode] = primary
                else:
                    # Each driver owns its inputs, image and argument list. Keep
                    # package/mode/scenario keys flat for the HTML and pair checks.
                    rows = result.pop("scenarios")
                    primary["scenarios"].update(rows)
                    primary.setdefault("additionalPrograms", {})[program.source] = dict(result, scenarios=list(rows))
        if tree_hash(packages) != installed or toolchain(xl, locations) != chain:
            raise ValueError("the installed kit changed during benchmarking")
    result = dict(schema=schema, toolchain=chain, extlibsSha256=installed, pairs=pairs, warm=warm,
                  packages=results, scope="Selected workloads. Cold is the first measured call after setup.")
    if schema == 3:
        result["recordsSha256"] = digest(out / "records.zip")
    if not verify_only or "workloadVersion" in saved:
        result["workloadVersion"] = version
    if sample_delay_ms:
        result["sampleDelayMs"] = sample_delay_ms
    if verify_only:
        if saved != result:
            raise ValueError("benchmark summary differs from verified samples and inputs")
    else:
        (out / "report.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf8")
    return result


def paired_allocations(counts):
    """Compare integer totals before any per-iteration division or rounding."""
    details = {}
    for phase in ("cold", "warm"):
        differences = []
        for pair, results in counts[phase].items():
            if results["c"] != results["xlang"]:
                differences.append(dict(pair=pair, **results))
        if differences:
            details[phase] = differences
    return details


def allocation_report(verified, records):
    """Include the discrepant pairs, including when the two medians still match."""
    keys = {f"{package}/{mode}/{name}" for package, modes in verified["packages"].items()
            for mode, run in modes.items() for name in run["scenarios"]}
    if keys != set(records):
        raise ValueError("allocation samples do not cover the verified scenarios")
    different = {key: records[key] for key in sorted(keys) if records[key]}
    total = len(keys)
    return dict(scenarios=total, pairs=verified["pairs"], warm=verified["warm"],
                fields=["allocations", "reallocations"], units="integer totals per measured block",
                allColdMatch=total - sum("cold" in item for item in different.values()),
                allWarmMatch=total - sum("warm" in item for item in different.values()),
                allMatch=total - len(different), differences=different)


def allocation_summary(result):
    """Count workloads whose warm XRT allocation and reallocation medians both match C."""
    total = matched = 0
    for modes in result["packages"].values():
        for row in modes.values():
            for scenario in row["scenarios"].values():
                warm = scenario["measurements"]["warm"]
                total += 1
                matched += all(warm["c"][key] == warm["xlang"][key]
                               for key in ("medianAllocations", "medianReallocations"))
    return f"{matched}/{total} scenarios match both warm XRT allocation medians"


def report_identity(verified):
    """Identify the measured build, even when the report is rendered on another OS."""
    chain = verified.get("toolchain")
    if not isinstance(chain, dict):
        return None
    for platform, cli, compiler, runtime in (("Windows", "xl.exe", "xlc.dll", "xl.dll"),
                                            ("Linux", "xl", "libxlc.so", "libxl.so")):
        names = (cli, compiler, runtime, "include/xrt.h")
        if set(chain) == set(names):
            hashes = {name: chain[name] for name in names}
            hashes["extlibs"] = verified.get("extlibsSha256")
            if all(isinstance(h, str) and re.fullmatch("[0-9a-f]{64}", h) for h in hashes.values()):
                return dict(platform=platform, runtime=runtime, sha256=hashes)
    return None


# Each suggestion describes when the caller may change the work or lifetime.
# Compare measured samples only within a single build, package and linkage.
RELATED = {
    "xcron": {
        "scheduler_open": ("scheduler_named", "移除任务后可在原调度器上继续注册。调度器改在循环外创建和关闭。"),
        "scheduler_saved": ("scheduler_prepared", "多次注册同一个动作时，可在循环外准备一次回调。每个任务仍独立保留引用。"),
        "scheduler_prepare_each": ("scheduler_prepared", "同一回调反复使用时，让准备对象跨轮次存活。右侧计量不包含它的一次性创建与关闭。"),
        "scheduler_named": ("scheduler_saved", "循环外保存一次回调，再传给 add。调度器仍会为每个任务保留回调。"),
    },
    "xacme": {
        "id": ("index", "已知名称时用 DnsProvider.IndexOf 查编号。需要显示名称时仍要取回字符串。"),
    },
    "xhttp": {
        "direct": ("match", "只核对已知键值时用 matchesAt，省去生成字符串。"),
        "snapshot": ("reader_refill", "每轮需要独立快照时，用 replaceFrom 刷新预先创建的快照，再读入缓冲区。上轮内容会被覆盖。"),
        "snapshot_cursor": ("reader_refill", "在同一快照上调用 replaceFrom，再用 nextInto 逐项读取。需要长期保留的字段应单独复制。"),
        "snapshot_text": ("reuse_buffer", "预留容量后用 replaceFrom 更新副本，再用 atInto 读取。后续读取会覆盖输出缓冲区。"),
        "snapshot_match": ("reader_match", "反复核对同一份快照时，直接调用快照的 matchesAt。此项不包含重新获取快照。"),
        "find_fields": ("find_index", "只需要位置时用 indexOf，按上次位置加一继续查找重复键。"),
        "snapshot_buffer": ("reader_refill", "用 replaceFrom 刷新已分配的快照，继续用 nextInto 读取。"),
        "clone_buffer": ("reuse_buffer", "提前预留容量，反复调用 replaceFrom。仅在无需同时保留多个副本时使用。"),
        "flags_text": ("flags", "用 hasValueAt 区分裸键和带等号的键，无需取出文本。"),
        "reader_new": ("reader_seek", "反复读取同一份快照时，用 seek 回到起点。要反映新内容需重新载入。"),
    },
    "xhttp-client": {
        "open": ("scoped", "只在回调期间访问客户端时可用 HttpClient.scoped。离开回调后客户端引用失效。"),
        "open-tls": ("scoped-tls", "TLS 客户端也可用 HttpClient.scoped。需要跨回调持有客户端时继续使用独立句柄。"),
    },
    "xhttp-server": {
        "lookup": ("probe", "只查路由编号、标志和所需容量时可用 probe，省去复制方法名和模板。"),
        "capture": ("matches", "取到路由信息后，只比较捕获值可用 params.matches。需要保留值时仍需复制。"),
        "visit": ("nested", "只在回调中读取参数时，可用 visit 配合 withParam。需要返回方法名和路由模板时仍用 lookup。"),
        "matches": ("dispatch", "只需要编号和参数时，用 visit 跳过方法名和模板的复制。"),
        "methods": ("compare-methods", "只检查允许的方法时可以用 methods.matches，按字节区分大小写。"),
        "dispatch": ("named", "没有外部状态时，可直接传入具名函数。本组把闭包的创建放在计时之前。"),
        "lifecycle": ("scoped", "临时索引可用 HttpRouter.scoped 在回调内注册和查询路由。回调结束后索引失效。"),
        "into": ("copied", "保留参数时，可用 valueInto 写入预先准备的缓冲区，或用 value 取得独立字节串。"
                 "两组都读取两字节参数。计时包含结果检查，C 端分别写入缓冲区和直接比较。"),
        "copied": ("named", "只比较路径段可用 params.matches。在回调结束后保留原始字节时仍需复制。"),
        "nested": ("named", "只比较值可直接调用 matches。要查看参数长度等属性时用 withParam。"),
        "publish": ("local-publish", "向空槽发布连接引用。已有目标槽时可以直接调用 retainInto。"
                    "本地变量组把数组取值移到计时和分配统计之外，每次调用单独计时。"),
        "occupied": ("local-occupied", "目标槽已占用时，retainInto 返回 false 并保留原引用。"
                     "本地变量组单独测量每次拒绝，不计从数组取得目标槽的成本。"),
        "retain": ("state", "已有有效引用且只需连接状态时可直接读 state。跨生命周期使用仍需保留引用。"),
    },
    "xllm": {
        "message": ("messageReset", "用 Message.reset 清空已有消息并指定角色。需要保留历史消息时请分开创建。"),
    },
    "xllm-session": {
        "state": ("stateBuffer", "用 stateNameInto 写入已有缓冲区，按返回的长度读取。"),
        "configOwner": ("configReset", "以默认配置重新开始时可用 SessionConfig.reset。先前的设置会被清除。"),
    },
    "xmail": {
        "inspect": ("info", "只取头字段数量等信息时用 messageInfo。多次读取正文和头字段时仍可保留 MessageView。"),
        "header-into": ("header-info", "只需定位原始字段时，messageHeaderInfo 可直接返回偏移和长度，省去复制。"),
        "lookup": ("header-info", "用 messageHeaderInfo 取得位置与长度。需要原始内容时保留对应的源字节。"),
        "part-into": ("part-info", "只需读取原始正文时，可用 messagePartInfo 定位，按 BodyOffset 和 BodyBytes 读取原邮件。"),
        "multipart": ("multipart-info", "仅统计分段时可用 messageMultipartInfo。需要逐段内容时仍可使用游标。"),
    },
    "xmqtt": {
        "publish": ("reuse", "用 publishFrameInto 写入已有缓冲区。发送端用完上一帧后再覆盖它。"),
        "prefix_into": ("prefix_range", "只需知道载荷在输入中的位置时，给 payloadRange 传入一帧的有效长度。"),
        "payload": ("payload_into", "用 payloadInto 把载荷写进已有缓冲区。如果需要同时保存多条载荷，请分别存放。"),
    },
    "xoauth2": {
        "client": ("configure", "已有可复用客户端时可用 useCustom 更新端点。独立配置要分开保存。"),
    },
    "xwork": {
        "subagent-row": ("subagent-reuse", "只读当前目录时，在循环外创建一次 SubagentDefinitionInfo，"
                         "再用 subagentDefinitionAt 覆写。需要保留旧目录时仍应获取快照。"),
        "subagent-reuse": ("subagent-policy", "只读权限和轮次上限时可用 subagentPolicyAt 按值取得策略。"
                           "需要名称、说明或提示词时请读取完整记录。"),
    },
    "xws-client": {
        "protocol_copy": ("protocol", "只验证协商结果时用 matchesProtocol。需要在握手后保留名称时再复制。"),
    },
    "xws-server": {
        "protocol_copy": ("protocol", "在升级回调内用 matchesProtocol 检查协议。需要保留名称时仍要复制。"),
        "dispatch_copy": ("dispatch", "路由参数与预期文本比较时可以直接用 matches。回环耗时还受调度影响。"),
    },
}


def related_cases(cases):
    """Hide missing alternatives in older or partial measurement sets."""
    result = {}
    for key in cases:
        package, mode, name = key.split("/", 2)
        suggestion = RELATED.get(package, {}).get(name)
        if suggestion:
            target, reason = suggestion
            other = f"{package}/{mode}/{target}"
            if other in cases:
                result[key] = dict(key=other, note=reason)
    return result


def write_html(path, verified, proof):
    """Embed only verified measurements and pair discrepancies, without paths or raw process logs."""
    template = Path(__file__).with_name("xrt_bench_report.html").read_text(encoding="utf8")
    cases = {f"{package}/{mode}/{name}": case["measurements"]
             for package, modes in verified["packages"].items()
             for mode, run in modes.items() for name, case in run["scenarios"].items()}
    data = dict(cases=cases, pairs=verified["pairs"], warm=verified["warm"],
                version=verified.get("workloadVersion", 1), sha256=proof["benchmarkSha256"],
                differences=proof["differences"])
    related = related_cases(cases)
    if related:
        data["related"] = related
    identity = report_identity(verified)
    if identity:
        data["identity"] = identity
    payload = json.dumps(data, allow_nan=False, separators=(",", ":")).replace("<", "\\u003c")
    with path.open("x", encoding="utf8", newline="\n") as stream:
        stream.write(template.replace("__XRT_MEASUREMENTS__", payload))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True,
                        help="results directory for report.json and records.zip (no binaries)")
    parser.add_argument("--package", action="append", choices=sorted(CASES))
    parser.add_argument("--linkage", choices=("static", "dynamic", "both"), default="both")
    parser.add_argument("--pairs", type=int, default=5)
    parser.add_argument("--warm", type=int, default=128)
    parser.add_argument("--sample-delay-ms", type=int, default=0,
                        help="wait before each sample process, outside timing (useful for loopback connections)")
    parser.add_argument("--xhttp-build", type=Path)
    parser.add_argument("--verify-only", action="store_true",
                        help="recheck --out with the original SDK, sources and options without running programs")
    parser.add_argument("--recorded-roots", nargs=2, metavar=("REPO", "SDK"),
                        help="with --verify-only, map the original absolute checkout and SDK paths to this checkout "
                             "and the directory of --xl when replaying compact Windows or Linux records")
    parser.add_argument("--allocation-pairs", type=Path, metavar="FILE",
                        help="save per-pair differences in cold and warm allocation counts to a new JSON file")
    parser.add_argument("--html", type=Path, metavar="FILE",
                        help="save an offline report with timings and paired allocation differences")
    args = parser.parse_args()
    try:
        outputs = [p.resolve() for p in (args.allocation_pairs, args.html) if p]
        if len(set(outputs)) != len(outputs) or any(p.exists() for p in outputs):
            raise ValueError("use distinct new paths for the requested reports")
        records = {} if outputs else None
        verified = measure(args.xl.resolve(), args.out.resolve(), args.package, args.linkage, args.pairs, args.warm,
                           args.xhttp_build, verify_only=args.verify_only, sample_delay_ms=args.sample_delay_ms,
                           allocation_pairs=records, recorded_roots=args.recorded_roots)
        print(allocation_summary(verified))
        if records is not None:
            proof = allocation_report(verified, records)
            proof["benchmarkSha256"] = digest(args.out / "report.json")
            if args.allocation_pairs:
                with args.allocation_pairs.open("x", encoding="utf8", newline="\n") as stream:
                    json.dump(proof, stream, indent=2)
                    stream.write("\n")
            if args.html:
                write_html(args.html, verified, proof)
            print(f"{proof['allMatch']}/{proof['scenarios']} scenarios match on every cold and warm pair")
    except (BadZipFile, OSError, ValueError, KeyError, TypeError, RuntimeError, subprocess.TimeoutExpired) as error:
        parser.exit(1, f"XRT paired benchmark failed: {error}\n")
