"""Compile the pinned XRT interfaces against the actual headers in an assembled kit.

This tests the native declarations seen by consumers on the current target.
It checks exported xlang literals against enabled native macros and enumerators.
It does not establish function reachability, runtime behavior or successful linkage.
"""

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from check_xjwt import run
from check_xrt_examples import copy_kit, stage_toolchain
from check_xrt_package_inputs import audit, digest, member, read
from check_xrt_surfaces import compile_flags
from inventory_xrt_extlibs import BASELINE, DEFAULT_OUT, SECTIONS, collect
from stage_xjwt_dynamic import exports_from_binary
from xrt_constant_runs import exercise
from xrt_language_constants import language_constants
from xrt_declaration_probe import declaration_probe, field_layout


def includes(root, native):
    if root.name == "xacme":
        # The resident component selects the full implementation. Only use
        # declarations here, so no duplicate implementation or host is linked.
        return ('#define XACME_MODULE_ALL\n#include "host-features.h"\n'
                '#include "host-wait.h"\n#include "xacme.h"')
    folder = root / "include"
    if native:
        headers = list(folder.glob("*_host.h"))
        if len(headers) != 1:
            raise ValueError(f"expected one native host header in {folder}")
        header = headers[0].name
    else:
        suffix = "_runtime" if root.name in ("xhttp-server", "xws-client", "xws-server", "xws-group") else ""
        header = "xlang_" + root.name.replace("-", "_") + suffix + ".h"
    member(folder, header)
    return f'#include "{header}"'


def select_mqtt(data, features):
    """The source-only MQTT profile omits the optional network modules."""
    def enabled(row):
        active = True
        for guard in row["guards"]:
            if re.fullmatch(r"ifndef XMQTT_[A-Z0-9_]+_H", guard):
                continue
            condition = re.fullmatch(r"if defined\((XMQTT_FEATURE_\w+)\)", guard)
            if not condition:
                raise ValueError(f"unrecognized MQTT condition: {guard}")
            active &= condition[1] in features
        return active

    return {section: {key: selected for key, rows in data[section].items()
                      if (selected := [entry for entry in rows if enabled(entry)])}
            for section in SECTIONS}


def consolidate_alias(key, rows):
    # On this selected profile every forward declaration refers to the
    # public typedef. Check the tag against that typedef even when only
    # the forward tag appears in the product and the SDK supplies the alias.
    declarations = {row["declaration"] for row in rows}
    for tag in ("struct", "union"):
        forward = f"{tag} {key};"
        if forward in declarations:
            alias = f"typedef {tag} {key} {key};"
            if not declarations <= {forward, alias}:
                raise ValueError(f"ambiguous tag for {key}")
            return [{"declaration": alias}]
    return rows


def probe_source(data, include):
    # Check signatures for static inline helpers too. They have no exported symbol.
    table = {section: dict(data[section]) for section in SECTIONS}
    functions = table["functions"]
    api = next(iter(functions.values()))[0]["declaration"].split()[0]
    for key, rows in table["inline"].items():
        row, = rows
        old = row["declaration"]
        if not old.startswith("static inline ") or key in functions:
            raise ValueError(f"unexpected inline {key}")
        functions[key] = [dict(declaration=api + " " + old[len("static inline "):] + ";")]
    extra = []
    for key, rows in list(table["macros"].items()):
        if "(" not in rows[0]["declaration"].split()[1]:
            continue
        # These macros are not constants. Exercise their selected GCC forms.
        if key in ("XHTTP_ALIGNOF", "XHTTP_OBJECT_ALIGNOF"):
            for name in ("char", "void*", "double", "long double"):
                extra.append(f"SAME({key}({name}), _Alignof({name}));")
        elif key == "XLLM_DEPRECATED":
            extra.append('XLLM_DEPRECATED("probe") void deprecated_probe(void);')
        else:
            raise ValueError(f"unclassified macro {key}")
        del table["macros"][key]
    for section in ("macros", "functions"):
        for key, rows in table[section].items():
            if len({row["declaration"] for row in rows}) != 1:
                raise ValueError(f"conflicting declarations of {key}")
            table[section][key] = rows[:1]
    table["aliases"] = {key: consolidate_alias(key, rows) for key, rows in table["aliases"].items()}
    return declaration_probe(table, {}, include=include, api=api) + "\n".join(extra) + "\n"


def identities(table):
    names = {section: sorted(table[section]) for section in SECTIONS}
    names["fields"] = sorted(f"{key}.{field}" for key, rows in table["records"].items()
                             if rows[0]["kind"] != "enum"
                             for field, _ in field_layout(rows[0]["fieldDeclarations"]))
    return names


def compile_package(root, sdk, work, info):
    name = root.name
    entry = read(work / "declarations" / (name + ".json"))
    command = compile_flags(root, sdk)
    command.remove("-S")
    command.extend(["-I", root / "upstream", "-Werror", "-x", "c"])
    native = bool(info.get("native"))
    include = includes(root, native)
    source = entry
    features = []
    if name == "xmqtt" and not native:
        defines = subprocess.run([*command, "-dM", "-E", "-"], input=include + "\n",
                                 text=True, stdout=subprocess.PIPE, check=True, timeout=120)
        features = sorted(re.findall(r"(?m)^#define (XMQTT_FEATURE_\w+)\b", defines.stdout))
        source = select_mqtt(entry, features)
        if not features or not source["functions"]:
            raise ValueError("no MQTT source features")
    language, checks = language_constants(root, source)
    code = probe_source(source, include) + checks
    unit = work / (name + ".c")
    unit.write_text(code, encoding="utf8", newline="\n")
    subprocess.run([*command, "-fsyntax-only", unit], check=True, timeout=180)
    expected, checked = identities(entry), identities(source)
    excluded = {key: sorted(set(values) - set(checked[key])) for key, values in expected.items()}
    return dict(packageSha256=info["sha256"], probeSha256=digest(unit), includes=include.splitlines(),
                selectedFeatures=features, languageConstants=language, checked=checked, excluded={k: v for k, v in excluded.items() if v})


def archive_symbols(output):
    # In POSIX nm format an archive member line ends with a colon.
    # Imports, data and local text must not satisfy a function definition.
    return {words[0] for line in output.splitlines()
            if len(words := line.split()) >= 3 and words[1] == "T"}


def match_providers(declarations, dependencies, symbols):
    """Resolve every declared function in both native variants to one owner."""
    result = {}
    for name in symbols:
        local = 0
        shared = {}
        for key in declarations[name]:
            paths = {kind: [owner for owner in [name, *dependencies[name]]
                            if owner in symbols and key in declarations[owner] and key in symbols[owner][kind]]
                     for kind in ("shared", "static")}
            if len(paths["shared"]) != 1 or paths["shared"] != paths["static"]:
                raise ValueError(f"missing or ambiguous provider for {name}.{key}: {paths}")
            owner, = paths["shared"]
            if owner == name:
                local += 1
            else:
                shared[key] = owner
        result[name] = dict(local=local, dependencies=shared)
    return result


def check_providers(root, packages, results):
    symbols, dependencies = {}, {}
    for name, info in packages.items():
        native = info.get("native")
        if not native:
            continue
        folder = root / name
        deps = read(folder / "xlang.package.json")["dependencies"]
        dependencies[name] = [dep["name"] for dep in deps]
        binary = member(folder, native["shared"]["file"])
        archive = member(folder, native["static"]["file"])
        table = run(["nm", "-g", "--defined-only", "--format=posix", archive], folder, os.environ)
        symbols[name] = dict(static=archive_symbols(table),
                             shared=set(exports_from_binary(binary, folder, os.environ)))
    declared = {n: set(row["checked"]["functions"]) for n, row in results.items()}
    matches = match_providers(declared, dependencies, symbols)
    for name, counts in matches.items():
        native = packages[name]["native"]
        results[name]["providers"] = dict(**counts, sharedSha256=native["shared"]["sha256"],
                                         staticSha256=native["static"]["sha256"])
    return sum(row["local"] for row in matches.values())


def inspect_kit(xrt, sdk, kit, jobs, *, xl=None, timeout=360):
    inputs = audit(xrt)
    with tempfile.TemporaryDirectory(prefix="xrt-abi-") as folder:
        work = Path(folder)
        if collect(xrt, read(BASELINE), work / "declarations") != read(DEFAULT_OUT):
            raise ValueError("pinned declaration inventory changed")
        platform = "win_x64" if os.name == "nt" else "linux_x64"
        staged = work / platform
        report = copy_kit(kit, staged, inputs, sdk / "xrt.h")
        packages = report["packages"]

        tools = None
        if xl:
            if digest(xl.parent / "include/xrt.h") != digest(sdk / "xrt.h"):
                raise ValueError("xl and the supplied SDK use different XRT headers")
            tools = stage_toolchain(xl, staged)

        def compile_one(name):
            root = staged / "extlibs" / name
            row = compile_package(root, sdk, work, packages[name])
            if xl:
                row["constantRuns"] = exercise(staged / xl.name, root, work / (name + "-runs"),
                                              row["languageConstants"]["matched"], timeout)
                print(name, row["constantRuns"]["assertions"], "constants passed JIT and AOT", flush=True)
            return row

        names = sorted(packages)
        with ThreadPoolExecutor(max_workers=jobs) as pool:
            results = dict(zip(names, pool.map(compile_one, names), strict=True))
        providers = check_providers(staged / 'extlibs', packages, results)
    counts = {}
    for mode in ("checked", "excluded"):
        totals = Counter()
        for row in results.values():
            totals.update({key: len(values) for key, values in row[mode].items()})
        counts[mode] = dict(totals)
    constants = {key: sum(len(row["languageConstants"][key]) for row in results.values())
                 for key in ("matched", "missing", "functionMacros", "otherExports")}
    return dict(schema=2, revision=report["revision"], languageConstants=constants, platform=platform,
                toolchain=tools,
                compiler=subprocess.check_output(["gcc", "--version"], text=True).splitlines()[0],
                target=subprocess.check_output(["gcc", "-dumpmachine"], text=True).strip(),
                sdkSha256=digest(sdk / "xrt.h"), kitSha256=digest(kit / "report.json"),
                inventorySha256=digest(DEFAULT_OUT), packages=results, summary=counts, providerFunctions=providers,
                scope="Native header types, signatures, layout, constants and selected helper macros. Native export and archive names. "
                      "Public xlang literals compared to selected C constants. Counts are per product. "
                      "Optional programs check public constants only. No function behavior or library linkage claim.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("xrt", "sdk", "kit", "out"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--xl", type=Path, help="also test matched public constants with JIT and standalone xlang")
    parser.add_argument("--timeout", type=int, default=360, help="timeout per xlang command in seconds")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--require-all", action="store_true",
                        help="return failure after writing the report if a feature was omitted")
    parser.add_argument("--require-constants", action="store_true",
                        help="require a public xlang literal for each enabled native constant")
    args = parser.parse_args()
    try:
        if args.out.resolve().is_relative_to(args.kit.resolve()) or args.out.exists():
            raise ValueError("choose a new report file outside the kit")
        report = inspect_kit(args.xrt.resolve(), args.sdk.resolve(), args.kit.resolve(), args.jobs,
                             xl=args.xl.resolve() if args.xl else None, timeout=args.timeout)
        args.out.parent.mkdir(parents=True, exist_ok=True)
        with args.out.open("x", encoding="utf8") as stream:
            json.dump(report, stream, sort_keys=True, indent=2)
            stream.write("\n")
        print(json.dumps(report["summary"], sort_keys=True))
        print(json.dumps(report["languageConstants"], sort_keys=True))
        if args.require_constants and report["languageConstants"]["missing"]:
            parser.exit(1, "missing xlang constants in the selected profile\n")
        if args.require_all and report["summary"]["excluded"]:
            parser.exit(1, "the installation profile omits some native declarations\n")
    except (ValueError, KeyError, RuntimeError, OSError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"XRT installed ABI check failed: {exc}\n")


if __name__ == "__main__":
    main()
