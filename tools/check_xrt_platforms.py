"""Compare matched Windows and Linux XRT kit audits at declaration granularity."""

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import tarfile
from zipfile import BadZipFile, ZipFile

from check_xrt_evidence import require, routes
from check_xrt_package_inputs import digest, read
from check_xrt_portable import read_inventory, tree_digest
from check_xrt_surfaces import totals
from eco_packages import XRT_BINDINGS
from inventory_xrt_extlibs import DEFAULT_OUT


TARGETS = {"win_x64": ("xl.exe", "xlc.dll", "xl.dll"), "linux_x64": ("xl", "libxlc.so", "libxl.so")}


def checked_package(name, platform, kit, files, abi, graph, inventory):
    """Keep platform-specific images out of the common declaration comparison."""
    package = kit["packages"][name]
    entry = abi["packages"][name]
    surface = graph["packages"][name]
    require(package["sha256"] == entry["packageSha256"] == surface["packageSha256"],
            f"{name}: mixed installation")
    names = entry["checked"]
    counts = inventory["products"][name]["uniqueNames"]
    require(not entry["excluded"] and names.keys() == set(counts) | {"fields"}
            and all(names[k] == sorted(set(names[k])) for k in names)
            and all(len(names[k]) == count for k, count in counts.items()), f"{name}: incomplete ABI")
    symbols = dict.fromkeys(names["functions"])
    paths = routes(name, symbols, surface, kit["packages"])

    constants = entry["languageConstants"]
    run = entry["constantRuns"]
    expected = len(constants["matched"])
    require(not constants["missing"] and run["assertions"] == expected
            and run["jit"] == run["standalone"] == f"{name} {expected}",
            f"{name}: incomplete constant runs")
    for key in ("imageSha256", "inputsSha256", "programSha256"):
        require(re.fullmatch("[a-f0-9]{64}", run[key]), f"{name}: invalid constant {key}")

    providers = {}
    if name == "xacme":
        require("native" not in package and "providers" not in entry, "unexpected resident provider")
    else:
        native = package["native"]
        require(native["platform"] == platform and native["sdkXrtHeaderSha256"] == abi["sdkSha256"],
                f"{name}: wrong provider target")
        row = entry["providers"]
        for mode in ("shared", "static"):
            spec = native[mode]
            path = f"extlibs/{name}/{spec['file']}"
            require(row[mode + "Sha256"] == spec["sha256"] == files[path], f"{name}: mixed {mode} provider")
        providers = dict(local=row["local"], dependencies=row["dependencies"])
        require(providers["local"] + len(providers["dependencies"]) == len(symbols),
                f"{name}: provider count mismatch")
        for symbol, owner in providers["dependencies"].items():
            require(symbol in symbols and owner != name and owner in kit["packages"]
                    and symbol in abi["packages"][owner]["checked"]["functions"],
                    f"{name}/{symbol}: bad provider owner")

    return dict(checked=names, includes=entry["includes"], features=entry["selectedFeatures"],
                probe=entry["probeSha256"], paths=paths, constants=constants,
                constantProgram=run["programSha256"], providers=providers)


def kit_sources(archive, files):
    """Check the packaged bytes, preserving exact example hashes across the two kits."""
    sources = {}
    seen = set()

    def verify(name, data):
        require(name in files and name not in seen, f"unexpected archive entry {name}")
        seen.add(name)
        require(hashlib.sha256(data).hexdigest() == files[name], f"archive input changed: {name}")
        if name.startswith("extlibs/") and name.endswith((".xl", ".c", ".h", ".S")):
            sources[name] = hashlib.sha256(data.replace(b"\r\n", b"\n")).hexdigest()

    if archive.name.endswith(".zip"):
        prefix = archive.stem + "/"
        with ZipFile(archive) as bundle:
            for item in bundle.infolist():
                require(item.filename.startswith(prefix) and not item.is_dir(), "unexpected ZIP entry")
                verify(item.filename[len(prefix):], bundle.read(item))
    else:
        prefix = archive.name.removesuffix(".tar.gz") + "/"
        with tarfile.open(archive, "r:gz") as bundle:
            for item in bundle:
                require(item.name.startswith(prefix) and item.isfile(), "unexpected tar entry")
                verify(item.name[len(prefix):], bundle.extractfile(item).read())
    require(seen == files.keys(), "archive is missing files")
    return sources


def check_sources(windows, linux):
    left, right = windows["sources"], linux["sources"]
    windows_only = sorted(left.keys() - right.keys())
    require(not right.keys() - left.keys() and all(
        k == "extlibs/xhttp/native/static/windows_static_stdio.c"
        or re.fullmatch(r"extlibs/[a-z0-9-]+/(vendor/win_stack_probe[.]S|native/(static/)?[a-z0-9_]+_preload[.]h)", k)
        for k in windows_only), "different source sets")
    different = [k for k in sorted(right) if left[k] != right[k]]
    require(not any(k.endswith(".xl") for k in different), "different xlang sources")
    require(all(re.fullmatch(r"extlibs/[a-z0-9-]+/include/[a-z0-9_]+_host(_sha)?[.]h", k) for k in different),
            "different native sources outside platform host headers")
    examples = [k for k in left if "/examples/" in k and k.endswith(".xl")]
    require(examples and all(windows["files"][k] == linux["files"][k] for k in examples),
            "different example bytes")
    return dict(examples=len(examples), languageFiles=sum(k.endswith(".xl") for k in left),
                lineEndings=sum(windows["files"][k] != linux["files"][k] and left[k] == right[k] for k in right),
                windowsOnly=windows_only, differingNativeSources=different)


def check_installation(kit, files):
    runtime = {k: bytes.fromhex(v) for k, v in files.items() if k.startswith(("examples/", "extlibs/"))}
    require(kit["runtimeSha256"] == tree_digest(runtime), "archive does not match the audited runtime")
    for name, entry in kit["packages"].items():
        require(entry["sha256"] == tree_digest(runtime, f"extlibs/{name}/"), f"{name}: wrong package files")


def checked_platform(platform, kit_dir, audit_dir):
    pattern = "*.zip" if platform == "win_x64" else "*.tar.gz"
    archives = list(kit_dir.glob(pattern))
    require(len(archives) == 1, f"{kit_dir}: expected one {pattern} distribution")
    archive, = archives
    inputs = dict(abi=audit_dir / "abi.json", paths=audit_dir / "paths.json",
                  kit=kit_dir / "kit.json", files=kit_dir / "inputs.json", inventory=DEFAULT_OUT)
    hashes = {k: digest(path) for k, path in inputs.items()}
    abi, graph, kit, inventory = (read(inputs[k]) for k in ("abi", "paths", "kit", "inventory"))
    files, checksum = read_inventory(inputs["files"], platform)
    require(checksum == hashes["files"], "file inventory changed")
    check_installation(kit, files)
    require(abi["schema"] == 2 and graph["schema"] == 1 and abi["platform"] == platform
            and abi["revision"] == graph["revision"] == kit["revision"] == inventory["revision"]
            and abi["kitSha256"] == graph["kitSha256"] == hashes["kit"]
            and abi["inventorySha256"] == hashes["inventory"], f"{platform}: incompatible audit inputs")
    require(abi["compiler"] == graph["compiler"] and abi["sdkSha256"] == graph["sdkSha256"]
            == files["include/xrt.h"], f"{platform}: incompatible SDK")
    toolchain = abi["toolchain"]
    require(set(TARGETS[platform]) | {"include/xrt.h", "include/xl_foreign_error.h", "include/xl_foreign_net.h"}
            <= toolchain.keys() and toolchain.items() <= files.items(), f"{platform}: mixed toolchain")
    products = kit["packages"]
    require(set(XRT_BINDINGS) == products.keys() == abi["packages"].keys() == graph["packages"].keys()
            == inventory["products"].keys() == kit["exampleCounts"].keys(), f"{platform}: package set changed")

    rows = {}
    checked = Counter()
    constants = Counter()
    for name in sorted(products):
        row = checked_package(name, platform, kit, files, abi, graph, inventory)
        checked.update({k: len(v) for k, v in row["checked"].items()})
        constants.update({k: len(v) for k, v in row["constants"].items()})
        rows[name] = row
    providers = sum(row["providers"].get("local", 0) for row in rows.values())
    require(abi["summary"] == dict(checked=dict(checked), excluded={}) and dict(constants) == abi["languageConstants"]
            and abi["providerFunctions"] == providers and totals(graph["packages"]) == graph["summary"],
            f"{platform}: stale totals")
    archive_hash = digest(archive)
    sources = kit_sources(archive, files)
    require(archive_hash == digest(archive), "archive changed during comparison")
    require(hashes == {k: digest(p) for k, p in inputs.items()}, "audit changed during comparison")
    summary = dict(revision=abi["revision"], sdkSha256=abi["sdkSha256"], checked=dict(checked),
                   constants=dict(constants), providerFunctions=providers, routes=graph["summary"])
    identity = dict(target=abi["target"], compiler=abi["compiler"], inputsSha256=hashes, archiveSha256=archive_hash)
    return dict(rows=rows, summary=summary, identity=identity, sources=sources, files=files)


def compare(windows, linux):
    require(windows["rows"].keys() == linux["rows"].keys(), "different product sets")
    for name, row in windows["rows"].items():
        other = linux["rows"][name]
        for key in sorted(row.keys() | other.keys()):
            require(key in row and key in other and row[key] == other[key], f"{name}: different {key}")
    require(windows["summary"] == linux["summary"], "different SDK or declaration totals")
    return dict(schema=1, packages=len(windows["rows"]), **windows["summary"], sources=check_sources(windows, linux),
                windows=windows["identity"], linux=linux["identity"],
                scope="Compares audited declaration identities, constant runs and language paths. "
                      "Native source differences are listed separately. "
                      "Does not verify function behavior, lifetime safety or performance.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("windows", "linux"):
        parser.add_argument("--" + name, type=Path, required=True, help="directory with abi.json and paths.json")
        parser.add_argument("--" + name + "-kit", type=Path, required=True, help="distribution with kit.json and inputs.json")
    args = parser.parse_args()
    try:
        report = compare(checked_platform("win_x64", args.windows_kit, args.windows),
                         checked_platform("linux_x64", args.linux_kit, args.linux))
    except (OSError, KeyError, TypeError, ValueError, BadZipFile, tarfile.TarError) as error:
        parser.exit(1, f"XRT platform comparison failed: {error}\n")
    print(json.dumps(report, indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
