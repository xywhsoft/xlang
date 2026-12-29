"""Trace public xlang entries into XRT package adapters and distinguish declared equivalents."""

import argparse
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from check_xhttp_server_surface import owned_shortcuts
from check_xhttp_surface import entries, shortest_paths
from check_xmqtt_surface import COMMIT, RESET, trace as trace_mqtt
from check_xrt_examples import copy_kit
from check_xrt_package_inputs import BINDINGS, audit, digest, member, read
from inventory_xrt_extlibs import BASELINE, collect


# Some versions append the compiler's node address. Edges use symbol
# numbers, so only the name and number belong in the graph.
SYMBOL = re.compile(r"(?m)^([^\s/]+)/([0-9]+) \([^\n]*\)(?:[ \t]+@0x[0-9A-Fa-f]+)?[ \t]*$")
EDGE = re.compile(r"([^\s/]+)/([0-9]+)(?!\d)")
SESSION_ALIASES = {"xllmEstimateTextTokens", "xllmEstimateMessageTokens"}
WS_ATTACH = {"xrtWsConnAttach", "xrtWsConnAttachTls"}


def unit_graph(text, unit):
    """Use GCC's first graph, before optimizations remove inline helpers and unused definitions."""
    _, marker, table = text.partition("Initial Symbol table:")
    table, end, _ = table.partition("Reclaimed Symbol table:")
    if not (marker and end):
        raise ValueError(f"no GCC initial symbol table in {unit}")
    headers = list(SYMBOL.finditer(table))
    labels, edges = {}, defaultdict(set)
    for i, match in enumerate(headers):
        block = table[match.end():headers[i + 1].start() if i + 1 < len(headers) else None]
        name, number = match.groups()
        visibility = re.search(r"(?m)^  Visibility:([^\n]*)", block)
        if not visibility or number in labels:
            raise ValueError(f"unexpected GCC symbol {name} in {unit}")
        # A static helper named e.g. 'complete' is local to one .c file. Static inlines
        # in the header probe are visible by name from generated xlang call sites.
        exported = "public" in visibility[1].split()
        labels[number] = name if exported or unit == "public-headers" else unit + ":" + name
        for line in re.findall(r"(?m)^  (?:Calls|References):([^\n]*)", block):
            edges[number].update(ref for _, ref in EDGE.findall(line))
    if not headers:
        raise ValueError(f"empty GCC graph in {unit}")
    if any(not refs <= labels.keys() for refs in edges.values()):
        raise ValueError(f"missing GCC reference in {unit}")
    return {labels[i]: {labels[ref] for ref in refs} for i, refs in edges.items()}


def compile_flags(root, sdk):
    modules, deps = {}, {}

    def include(name):
        if name in deps:
            return
        folder = member(root.parent, name, directory=True)
        deps[name] = folder
        spec = read(folder / "xlang.package.json")
        modules.update(dict.fromkeys(spec["artifact"]["xrtModules"]))
        for row in spec["dependencies"]:
            include(row["name"])

    include(root.name)
    args = ["gcc", "-std=gnu11", "-O0", "-S", *("-D" + x for x in modules), "-I", sdk]
    for folder in deps.values():
        args.extend(["-I", folder / "include"])
    return args + ["-I", root / "native", "-include", sdk / "__xl_runtime/xrt_decl.h",
                   "-include", sdk / "__xl_runtime/xruntime_decl.h"]


def units(root, spec, sources):
    # Optional source groups are part of the surface even if an individual program
    # does not select them. Never include tests, benchmarks or example C files.
    files = [k for k in spec["cSources"] if k != "native/host_bootstrap.c"]
    files.extend(g["source"] for g in spec.get("cSourceGroups", []))
    provider = "native/" + root.name.replace("-", "_") + ".c"
    for path in files:
        if path != provider:
            yield path, member(root, path), None
    # The prebuilt provider is absent from the kit's cSources. Some package adapters
    # must be compiled inside the provider (including allocator-specific cleanup).
    upstream = BINDINGS / root.name
    native = member(upstream, provider)
    if any(line.strip() and not line.startswith("#") for line in native.read_text("utf8").splitlines()):
        yield provider, native, None

    headers = set()
    for text in sources.values():
        headers.update(re.findall(r'@header\("([\w./-]+)"\)', text))
    code = ""
    for header in sorted(headers):
        if (root / "include" / header).is_file():
            member(root / "include", header)
            code += f'#include "{header}"\n'
    if code:
        yield "public-headers", None, code.encode()


def header_aliases(command, code):
    """Resolve active object-like adapter aliases that leave no GCC function node."""
    # Use the same defines, include order and target as the header probe.
    # Only an exact identifier can forward a name. A function-like macro
    # or expression needs its own evidence of the call it makes.
    flags = [arg for arg in command if arg != "-S"]
    result = subprocess.run([*flags, "-E", "-dM", "-"], input=code, capture_output=True, timeout=300)
    if result.returncode:
        raise ValueError(f"preprocessing public headers: {result.stderr.decode('utf8', 'replace')[-1500:]}")
    aliases = {}
    for line in result.stdout.decode("utf8", "replace").splitlines():
        match = re.fullmatch(r"#define[ \t]+(xl6\w+)[ \t]+([A-Za-z_]\w*)[ \t]*", line, re.ASCII)
        if match and match[1] != match[2]:
            aliases[match[1]] = match[2]
    return aliases


def compile_unit(job):
    root, key, path, code, sdk, work = job
    dest = work / (key.replace("/", "-") + ".cg")
    # Use the original include graph for a provider-only translation unit.
    folder = BINDINGS / root.name if path and path.is_relative_to(BINDINGS) else root
    command = compile_flags(folder, sdk)
    if code:
        command.extend(["-fkeep-inline-functions", "-x", "c"])
    aliases = header_aliases(command, code) if key == "public-headers" else {}
    command += ["-fdump-ipa-cgraph=" + str(dest), "-o", os.devnull, path or "-"]
    result = subprocess.run(command, input=code, capture_output=True, timeout=300)
    if result.returncode:
        raise ValueError(f"{root.name} {key}: {result.stderr.decode('utf8', 'replace')[-1500:]}")
    graph = unit_graph(dest.read_text("utf8"), key)
    for alias, target in aliases.items():
        graph.setdefault(alias, set()).add(target)
    return graph, digest(path) if path else None


def inspect_package(root, sdk, work, pool):
    spec = read(root / "xlang.package.json")["artifact"]
    sources = {k: member(root, k).read_text("utf8") for k in spec["xlSources"]}
    public, graph = entries(sources)
    work.mkdir()
    jobs = [(root, *row, sdk, work) for row in units(root, spec, sources)]
    hashes = {}
    for job, (edges, checksum) in zip(jobs, pool.map(compile_unit, jobs)):
        for symbol, targets in edges.items():
            graph[symbol].update(targets)
        if checksum:
            hashes[job[1]] = checksum
    return public, graph, hashes, sources


def resolve(name, expected, roots, bindings):
    """Report symbolic paths, without inferring behavior from reachability."""
    origin = set(expected)
    expected = origin.copy()
    public, graph, hashes, sources = bindings[name]
    shared, equivalent = {}, {}
    if name == "xllm-session":
        if not SESSION_ALIASES <= expected:
            raise ValueError("check shared token declarations")
        methods, adapters, _, _ = bindings["xllm"]
        for symbol, path in shortest_paths(adapters, methods, SESSION_ALIASES).items():
            shared[symbol] = dict(package="xllm", path=path)
        expected -= SESSION_ALIASES
    elif name == "xws":
        if not WS_ATTACH <= expected:
            raise ValueError("check transport attachment declarations")
        methods, adapters, _, _ = bindings["xws-client"]
        for symbol, path in shortest_paths(adapters, methods, WS_ATTACH).items():
            shared[symbol] = dict(package="xws-client", path=path)
        expected -= WS_ATTACH
    paths = shortest_paths(graph, public, expected)
    if name == "xhttp-server":
        files = ("include/xlang_http_mux.h", "native/server.c", "native/mux.c", "src/server.xl")
        package = roots / name
        sources = {k: member(package, k).read_text("utf8") for k in files}
        header = member(package, "vendor/xhttp-server.h").read_text("utf8")
        for symbol, row in owned_shortcuts(header, sources, public).items():
            method, = row["members"]
            target = row["scope"].split()[-1]
            route = shortest_paths(graph, {method}, {target})
            if target not in route:
                raise ValueError(f"{method}: missing owned registration path")
            equivalent[symbol] = route[target]
    if name == "xmqtt" and "ServerSessionRequest.complete" in public:
        text = member(roots / name, "vendor/xmqtt.h").read_text("utf8")
        paths = trace_mqtt(sources, graph, expected, text)
        route = shortest_paths(graph, {"ServerSessionRequest.complete"}, {COMMIT})
        if COMMIT not in route:
            raise ValueError("missing session completion path")
        equivalent[RESET] = route[COMMIT]
    missing = origin - paths.keys() - shared.keys() - equivalent.keys()
    if len(paths) + len(shared) + len(equivalent) + len(missing) != len(origin):
        raise ValueError(f"{name}: overlapping or unknown symbols")
    return dict(declared=len(origin), paths=paths, shared=shared, equivalent=equivalent,
                untraced=sorted(missing), translationUnits=hashes)


def totals(products):
    fields = ("paths", "shared", "equivalent", "resident", "untraced")
    counts = {key: sum(len(row.get(key, ())) for row in products.values()) for key in fields}
    declared = sum(row["declared"] for row in products.values())
    if sum(counts.values()) != declared:
        raise ValueError("inconsistent declaration counts")
    return dict(declared=declared, **counts)


def inspect_kit(xrt, sdk, kit, jobs):
    base = read(BASELINE)
    inputs = audit(xrt)
    with tempfile.TemporaryDirectory(prefix="xrt-surfaces-") as temp:
        work = Path(temp)
        if collect(xrt, base, work / "declarations") != read(BASELINE.with_name("declarations.json")):
            raise ValueError("pinned declaration inventory changed")
        runtime = work / ("win_x64" if os.name == "nt" else "linux_x64")
        report = copy_kit(kit, runtime, inputs, sdk / "xrt.h")
        packages = report["packages"]
        root = runtime / "extlibs"
        bindings, result = {}, {}
        with ThreadPoolExecutor(max_workers=jobs) as pool:
            for name in sorted(packages):
                if name != "xacme":
                    bindings[name] = inspect_package(root / name, sdk, work / name, pool)
        for name in sorted(packages):
            declarations = read(work / "declarations" / (name + ".json"))["functions"]
            if name == "xacme":
                # Resident adapters are compiled in the runtime, outside the extension kit.
                reviewed = read(BINDINGS / "xacme/api-map.json")
                if (reviewed["upstreamRevision"] != report["revision"]
                        or reviewed["functions"].keys() != declarations.keys()):
                    raise ValueError("stale resident XACME mapping")
                row = dict(declared=len(declarations), resident=reviewed["functions"], untraced=[])
            else:
                row = resolve(name, declarations, root, bindings)
            row["packageSha256"] = packages[name]["sha256"]
            result[name] = row
            print(name, row["declared"], len(row["untraced"]), "untraced", flush=True)
    return dict(schema=1, summary=totals(result), revision=report["revision"], kitSha256=digest(kit / "report.json"),
                sdkSha256=digest(sdk / "xrt.h"), packages=result,
                compiler=subprocess.check_output(["gcc", "--version"], text=True).splitlines()[0],
                scope="Manifest xlang sources, named drops, GCC calls and references, including selectable "
                      "translation units. Resident mappings and equivalent paths are separate. Static evidence only.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("xrt", "sdk", "kit", "out"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--require-all", action="store_true",
                        help="return a failure after writing the report if any declarations are untraced")
    args = parser.parse_args()
    try:
        if args.out.resolve().is_relative_to(args.kit.resolve()):
            raise ValueError("write the audit outside the input kit")
        if args.out.exists():
            raise ValueError("choose a new report file")
        report = inspect_kit(args.xrt.resolve(), args.sdk.resolve(), args.kit.resolve(), args.jobs)
        args.out.parent.mkdir(exist_ok=True, parents=True)
        with args.out.open("x", encoding="utf8") as target:
            json.dump(report, target, indent=2, ensure_ascii=False, sort_keys=True)
            target.write("\n")
        print(json.dumps(report["summary"], sort_keys=True))
        if args.require_all and report["summary"]["untraced"]:
            parser.exit(1, "untraced XRT declarations remain\n")
    except (OSError, KeyError, ValueError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"XRT surface audit failed: {exc}\n")


if __name__ == "__main__":
    main()
