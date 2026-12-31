"""Check the XRT package and example trees in a ZIP or tarball without extracting it."""

import argparse
import base64
from collections import Counter
import hashlib
import io
import json
from pathlib import Path
import posixpath
import re
import stat
import tarfile
import zipfile

from eco_packages import XRT_BINDINGS


SDK_HEADERS = {"include/xrt.h", "include/xl_foreign_net.h", "include/xl_foreign_error.h"}


# Each generated host header pins the implementation it loads and, for
# consumers, the implementations it expects from other native packages.
NETWORK_HOSTS = {
    "xhttp": ("xhttp", "XHTTP_HOST", {"XHTTP": "xhttp"}),
    "xhttp-policy": ("xhttp_policy", "XHTTP_POLICY", {"": "xhttp-policy", "XHTTP": "xhttp"}),
    "xhttp-client": ("xhttp_client", "XHTTP_CLIENT_HOST",
                     {"": "xhttp-client", "XHTTP": "xhttp", "POLICY": "xhttp-policy"}),
    "xhttp-server": ("xhttp_service", "XL6_XHTTP_SERVICE", {"": "xhttp-server", "HTTP": "xhttp"}),
    "xws": ("xws", "XL6_XWS", {"SOURCE": "xws"}),
    "xws-client": ("xws_client", "XL6_XWS_CLIENT",
                   {"SOURCE": "xws-client", "XWS": "xws", "XHTTP_CLIENT": "xhttp-client",
                    "XHTTP": "xhttp", "XHTTP_POLICY": "xhttp-policy"}),
    "xws-server": ("xws_server", "XL6_XWS_SERVER",
                   {"SOURCE": "xws-server", "XWS": "xws", "XHTTP_SERVER": "xhttp-server", "XHTTP": "xhttp"}),
    "xws-group": ("xws_group", "XL6_XWS_GROUP", {"SOURCE": "xws-group", "XWS": "xws"}),
}


def check_network_hosts(headers, contracts, hashes, sdk):
    """Runtime-only trees omit the SDK. Their hosts must still agree on its hash."""
    for path, name in headers.items():
        if path not in contracts:
            raise ValueError(f"missing {name} host contract")
        _, prefix, dependencies = NETWORK_HOSTS[name]
        pins = {}
        for line in contracts[path].splitlines():
            if not line.strip():
                continue
            match = re.fullmatch(r'\s*#define\s+(\w+)\s+"([a-f0-9]{64})"\s*', line)
            if not match or match[1] in pins:
                raise ValueError(f"invalid or duplicate {name} host pin")
            pins[match[1]] = match[2]
        current = pins.pop(prefix + "_XRT_SHA256", None)
        if not current or (sdk is not None and current != sdk):
            raise ValueError(f"{name} host contract disagrees with the XRT SDK")
        sdk = current
        for field, provider in dependencies.items():
            source = f"extlibs/{provider}/vendor/{provider}.h"
            key = prefix + ("_" + field if field else "") + "_SHA256"
            if source not in hashes or pins.pop(key, None) != hashes[source].hex():
                raise ValueError(f"{name} host contract disagrees with {provider} implementation")
        if pins:
            raise ValueError(f"unexpected {name} host pin: {min(pins)}")


def tree_digest(hashes, prefix=""):
    """Match eco_packages.digest for a runtime or its extlibs subtree."""
    tree = hashlib.sha256()
    for key in sorted(hashes):
        if key.startswith(prefix):
            tree.update(key.removeprefix(prefix).encode("utf8") + b"\0" + hashes[key])
    return tree.hexdigest()


def check_packages(stage, hashes, sources, manifests):
    combined = stage.get("combinedImports", {})
    if (not isinstance(combined, dict) or combined.get("passed") is not True
            or combined.get("packages") != sorted(XRT_BINDINGS)
            or stage.get("extlibsSha256") != tree_digest(hashes, "extlibs/")):
        raise ValueError("incomplete combined imports or stale extlibs tree")
    counts = Counter(key.split("/", 1)[0] for key in sources)
    for name, row in stage["packages"].items():
        base = f"extlibs/{name}/"
        if (row.get("count") != counts[name]
                or row.get("manifestSha256") != hashes[base + "xlang.package.json"].hex()):
            raise ValueError(f"stale staged manifest or example count for {name}")
        if name == "xacme":
            if "static" in row:
                raise ValueError("unexpected static variant for resident XACME")
            continue
        key = base + "native/static/xlang.package.json"
        variant = manifests[key]
        path = "native/static/" + variant["links"][0].removeprefix("./")
        expected = dict(file=path, sha256=hashes[base + path].hex(), manifestSha256=hashes[key].hex())
        if row.get("static") != expected:
            raise ValueError(f"stale staged static variant for {name}")


def check_reports(stage_report, run_report, runtime_sha256, platform, hashes, sources, toolchain, manifests):
    """Bind the archived SDK and guide to the matching check and execution reports."""
    stage_bytes = stage_report.read_bytes()
    stage = json.loads(stage_bytes)
    executable = "xl.exe" if platform == "win_x64" else "xl"
    if (stage["kitSha256"] != runtime_sha256 or set(stage["packages"]) != set(XRT_BINDINGS)
            or executable not in toolchain or stage["toolchain"] != toolchain):
        raise ValueError("stage report does not match the archived runtime or toolchain")
    check_packages(stage, hashes, sources, manifests)
    if not isinstance(stage.get("revision"), str) or not stage["revision"]:
        raise ValueError("missing stage revision")
    examples = stage["examples"]
    if (stage["passed"] != len(sources) or stage["total"] != len(sources)
            or set(examples) != {"extlibs/" + key for key in sources}):
        raise ValueError("incomplete staged example inventory")
    programs = {}
    for path, record in examples.items():
        if (record["passed"] is not True or record["role"] not in ("support", "program")
                or record["sha256"] != hashes[path].hex()):
            raise ValueError(f"unchecked or stale example: {path}")
        if record["role"] == "program":
            _, package, _, entry = path.split("/", 3)
            programs[package + "/" + entry.removesuffix(".xl")] = path
    if run_report is None:
        return programs, None, stage["revision"]

    runs = json.loads(run_report.read_bytes())
    if not isinstance(runs, dict):
        raise ValueError("expected an execution report")
    if (runs["stagingSha256"] != hashlib.sha256(stage_bytes).hexdigest()
            or runs["revision"] != stage["revision"]):
        raise ValueError("execution report belongs to a different stage")
    if (not isinstance(runs["cases"], dict) or runs.get("reviewed") is not True
            or runs.get("allPackages") is not True
            or runs.get("packageCount") != len(XRT_BINDINGS) or set(runs["cases"]) != set(programs)
            or runs["passed"] != len(programs) or runs["total"] != len(programs)):
        raise ValueError("expected a complete reviewed execution report")
    outputs = {}
    for key, path in programs.items():
        package, stem = key.split("/", 1)
        case = runs["cases"][key]
        if (not isinstance(case, dict) or case["example"] != stem or "error" in case
                or not isinstance(case["jit"], str) or case["jit"] != case["aot"]):
            raise ValueError(f"inconsistent execution results for {key}")
        archive = None
        if package != "xacme":
            manifest = manifests[f"extlibs/{package}/native/static/xlang.package.json"]
            archive = manifest["native"]["sha256"]
        if case.get("archiveSha256") != archive:
            raise ValueError(f"execution used a different archive for {key}")
        outputs[path] = case["jit"]
    return programs, outputs, stage["revision"]


def check_downloads(html, sources, *, staged=None, outputs=None, platform=None, revision=None):
    """Verify example text and self-contained downloads against the installed package sources."""
    from xrt_example_guide import IMPORT, MQTT_SUPPORT, SUPPORT, walk_sources

    marker = '<script id="records" type="application/json">'
    if html.count(marker) != 1:
        raise ValueError("missing or ambiguous guide data")
    data, end, _ = html.split(marker, 1)[1].partition("</script>")
    if not end:
        raise ValueError("unterminated guide data")
    records = json.loads(data)
    if platform is not None and records.get("platform") != platform:
        raise ValueError("guide platform does not match archive")
    if revision is not None and records.get("revision") != revision:
        raise ValueError("guide revision does not match stage")
    programs = sources.keys() - SUPPORT - MQTT_SUPPORT
    if staged is not None and set(staged.values()) != {"extlibs/" + k for k in programs}:
        raise ValueError("staged program roles differ from the guide")
    seen = set()
    for package, path, _, _, output, text in records["examples"]:
        if not isinstance(path, str):
            raise ValueError("invalid example path in guide")
        key = path.removeprefix("extlibs/")
        valid_output = isinstance(output, str) if key in programs else output is None
        if (key == path or key in seen or key not in sources or package != key.split("/")[0]
                or text != sources[key].decode("utf-8-sig")
                or not valid_output):
            raise ValueError(f"incorrect example or role in guide: {path}")
        if outputs is not None and key in programs and output != outputs[path]:
            raise ValueError(f"guide output differs from execution: {path}")
        seen.add(key)
    if not programs or seen != sources.keys() or set(records["bundles"]) != {"extlibs/" + k for k in programs}:
        raise ValueError("incomplete guide inventory")

    def imports(key):
        for path in IMPORT.findall(sources[key].decode("utf-8-sig")):
            target = posixpath.normpath(posixpath.join(posixpath.dirname(key), path))
            if target not in sources:
                raise ValueError(f"{key} imports missing example source {path}")
            yield target

    reached = set()
    multiple = 0
    for key in sorted(programs):
        listed, payload = records["bundles"]["extlibs/" + key]
        required = walk_sources(key, imports)
        with zipfile.ZipFile(io.BytesIO(base64.b64decode(payload, validate=True))) as bundle:
            if listed != required or bundle.namelist() != required:
                raise ValueError(f"incorrect source list for {key}")
            for item in bundle.infolist():
                source = sources[item.filename]
                if (stat.S_ISLNK(item.external_attr >> 16) or item.file_size != len(source)
                        or bundle.read(item) != source):
                    raise ValueError(f"incorrect download for {key}: {item.filename}")
        reached.update(required)
        multiple += int(len(required) > 1)
    if reached != sources.keys():
        raise ValueError("unreachable guide support source")
    return dict(programs=len(programs), support=len(sources) - len(programs), multiFile=multiple)


def read_inventory(path, platform):
    """Read a separately supplied file list for the CLI, legal notices and kit."""
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError(f"duplicate inventory entry: {key}")
            result[key] = value
        return result

    raw = path.read_bytes()
    files = json.loads(raw, object_pairs_hook=unique)
    if not isinstance(files, dict):
        raise ValueError("expected an inventory mapping relative paths to SHA-256 hashes")
    for key, value in files.items():
        if ("\\" in key or any(part in ("", ".", "..") for part in key.split("/"))
                or not isinstance(value, str) or len(value) != 64
                or any(c not in "0123456789abcdef" for c in value)):
            raise ValueError(f"invalid inventory entry: {key}")
    required = SDK_HEADERS | {"LICENSE", "THIRD_PARTY_NOTICES.md"}
    if platform == "win_x64":
        required.update(("xl.exe", "xlc.dll", "xl.dll"))
        if len({key.casefold() for key in files}) != len(files):
            raise ValueError("ambiguous Windows inventory paths")
    else:
        required.update(("xl", "libxlc.so", "libxl.so"))
    if missing := required.difference(files):
        raise ValueError(f"incomplete CLI inventory: {sorted(missing)}")
    return files, hashlib.sha256(raw).hexdigest()


def compare_sources(files, platform, peer_inventory):
    """Compare the full xlang source set and shared SDK headers, not native artifacts."""
    other = "linux_x64" if platform == "win_x64" else "win_x64"
    peer, digest = read_inventory(peer_inventory, other)
    sources = {key for key in files if key.lower().endswith(".xl")}
    other_sources = {key for key in peer if key.lower().endswith(".xl")}
    if sources != other_sources:
        raise ValueError(f"xlang source sets differ from {other}: {sorted(sources ^ other_sources)}")
    if not sources:
        raise ValueError("no xlang sources to compare")
    for key in sorted(sources | SDK_HEADERS):
        if files[key] != peer[key]:
            raise ValueError(f"source differs from {other} inventory: {key}")
    return dict(platform=other, inventorySha256=digest, xlangFiles=len(sources), sdkHeaders=len(SDK_HEADERS))


def compare_examples(sources, checkout):
    """Compare a native kit to the lesson sources used by the staging tool."""
    from check_xrt_examples import kit_lesson_sources

    local = {}
    counts = {}
    for name in sorted(XRT_BINDINGS):
        paths = kit_lesson_sources(name, native=True, bindings=checkout / "lib/bindings", root=checkout)
        if not paths:
            raise ValueError(f"no example sources for {name} in {checkout}")
        counts[name] = len(paths)
        local.update({f"{name}/{key.as_posix()}": path for key, path in paths.items()})

    missing = local.keys() - sources.keys()
    extra = sources.keys() - local.keys()
    if missing or extra:
        raise ValueError(f"archive examples differ from checkout: missing {sorted(missing)}, extra {sorted(extra)}")

    hashes = {}
    for key, path in local.items():
        source = path.read_bytes().replace(b"\r\n", b"\n")
        if source != sources[key].replace(b"\r\n", b"\n"):
            raise ValueError(f"archive example differs from checkout: {key}")
        hashes[key] = hashlib.sha256(source).digest()
    return dict(files=len(hashes), byPackage=counts, normalizedSha256=tree_digest(hashes))


def check_tree(archive, prefix, platform, runtime_sha256, *, guide=None, stage_report=None, run_report=None,
               inventory=None, peer_inventory=None, example_checkout=None, guide_file=None, guide_sha256=None):
    """Match the digest of stage_xrt_distribution's runtime, excluding the added CLI."""
    if run_report is not None and stage_report is None:
        raise ValueError("an execution report requires a stage report")
    if guide is not None and guide_file is not None:
        raise ValueError("choose one guide source")
    check_guide = guide is not None or guide_file is not None
    if stage_report is not None and not check_guide:
        raise ValueError("a stage report requires a guide")
    if guide_sha256 is not None and not check_guide:
        raise ValueError("a guide digest requires a guide")
    if peer_inventory is not None and inventory is None:
        raise ValueError("--peer-inventory requires --inventory")
    if inventory is not None:
        pending, inventory_hash = read_inventory(inventory, platform)
        file_count = len(pending)
        if peer_inventory is not None:
            parity = compare_sources(pending, platform, peer_inventory)
    toolchain = {}
    hashes = {}
    manifests = {}
    session_header = "extlibs/xllm-session/include/xllm_session_host_sha.h"
    work_header = "extlibs/xwork/include/xwork_host_sha.h"
    network_headers = {f"extlibs/{name}/include/{stem}_host_sha.h": name
                       for name, (stem, _, _) in NETWORK_HOSTS.items() if name in XRT_BINDINGS}
    contracts = {}
    sources = {}
    guide_bytes = None
    if guide is not None and (not guide.endswith(".html") or "/" in guide or "\\" in guide):
        raise ValueError("expected a guide filename in the kit root")
    prefix = prefix.rstrip("/") + "/"

    cli_files = {"xl.exe", "xlc.dll", "xl.dll", "xl", "libxlc.so", "libxl.so"}

    def record(path, stream, mode):
        nonlocal guide_bytes
        key = path.removeprefix(prefix)
        if inventory is not None:
            if key == path or key not in pending:
                raise ValueError(f"unexpected or duplicate archive file: {path}")
            if platform == "linux_x64" and key == "xl" and not mode & stat.S_IXUSR:
                raise ValueError("Linux xl is not executable")
        elif key == path:
            return
        if guide is not None and key == guide:
            if guide_bytes is not None:
                raise ValueError("duplicate guide in archive")
            guide_bytes = stream.read()
            checksum = hashlib.sha256(guide_bytes).hexdigest()
        elif key == "include/xrt.h" or (
                stage_report is not None and (key.startswith("include/") or key in cli_files)):
            if key in toolchain:
                raise ValueError(f"duplicate toolchain member: {key}")
            checksum = toolchain[key] = hashlib.file_digest(stream, "sha256").hexdigest()
        elif key.startswith(("extlibs/", "examples/")):
            record_runtime(key, stream)
            checksum = hashes[key].hex()
        elif inventory is not None:
            checksum = hashlib.file_digest(stream, "sha256").hexdigest()
        else:
            return
        if inventory is not None and pending.pop(key) != checksum:
            raise ValueError(f"archive file differs from inventory: {key}")

    def record_runtime(key, stream):
        if key in hashes or "\\" in key or any(p in ("", ".", "..") for p in key.split("/")):
            raise ValueError(f"duplicate or noncanonical kit path: {prefix}{key}")
        # examples/learn/extlibs/... belongs to a separate lesson catalog.
        parts = key.split("/")
        if ((check_guide or example_checkout is not None) and len(parts) >= 4
                and parts[0] == "extlibs" and parts[1] in XRT_BINDINGS
                and parts[2] == "examples" and key.endswith(".xl")):
            content = stream.read()
            sources[key.removeprefix("extlibs/")] = content
            hashes[key] = hashlib.sha256(content).digest()
        elif key in (session_header, work_header) or key in network_headers:
            content = stream.read()
            hashes[key] = hashlib.sha256(content).digest()
            contracts[key] = content.decode("utf8")
        elif key == "examples/packages/xmqtt.md":
            # A copied guide can agree with the inventory but describe the other SDK.
            content = stream.read()
            targets = re.findall(r"^此目录包含 `([^`\n]+)`", content.decode("utf8"), re.MULTILINE)
            if targets != [platform]:
                raise ValueError(f"XMQTT guide must describe {platform}, found {targets}")
            hashes[key] = hashlib.sha256(content).digest()
        elif key.endswith("/xlang.package.json"):
            content = stream.read()
            hashes[key] = hashlib.sha256(content).digest()
            manifests[key] = json.loads(content)
        else:
            hashes[key] = hashlib.file_digest(stream, "sha256").digest()

    if zipfile.is_zipfile(archive):
        with zipfile.ZipFile(archive) as handle:
            for entry in handle.infolist():
                if stat.S_ISLNK(entry.external_attr >> 16):
                    raise ValueError(f"symlink in ZIP: {entry.filename}")
                if not entry.is_dir():
                    with handle.open(entry) as stream:
                        record(entry.filename, stream, entry.external_attr >> 16)
    else:
        with tarfile.open(archive, "r:*") as handle:
            for entry in handle:
                if entry.isdir():
                    continue
                if not entry.isfile():
                    raise ValueError(f"non-file in tarball: {entry.name}")
                with handle.extractfile(entry) as stream:
                    record(entry.name, stream, entry.mode)

    if inventory is not None and pending:
        raise ValueError(f"missing archive file: {min(pending)}")
    if tree_digest(hashes) != runtime_sha256:
        raise ValueError("archive contents differ from the staged runtime")

    names = set(XRT_BINDINGS)
    variants = names - {"xacme"}
    main = {f"extlibs/{n}/xlang.package.json" for n in names}
    static = {f"extlibs/{n}/native/static/xlang.package.json" for n in variants}
    if set(manifests) != main | static:
        raise ValueError("unexpected package or static variant inventory")
    check_network_hosts(network_headers, contracts, hashes, toolchain.get("include/xrt.h"))
    if "xllm-session" in names:
        from check_xllm_host import verify_session_contract

        model = manifests["extlibs/xllm/xlang.package.json"]
        if session_header not in contracts:
            raise ValueError("missing xllm-session host contract")
        verify_session_contract(model["artifact"]["xrtModules"],
                                lambda key: hashes["extlibs/" + key].hex(), contracts[session_header])
    if "xwork" in names:
        from check_xwork import DEPENDENCIES, verify_work_contract

        if work_header not in contracts:
            raise ValueError("missing xwork host contract")
        modules = {name: manifests[f"extlibs/{name}/xlang.package.json"]["artifact"]["xrtModules"]
                   for name in DEPENDENCIES}
        verify_work_contract(modules, lambda key: hashes["extlibs/" + key].hex(), contracts[work_header])
    for name in sorted(names):
        base = f"extlibs/{name}/"
        package = manifests[base + "xlang.package.json"]
        if package["name"] != name:
            raise ValueError(f"incorrect package identity: {name}")
        if name not in variants:
            if package.get("native"):
                raise ValueError("expected the resident XACME package")
            continue
        shared = package["native"]
        if shared["variants"]["static"] != "native/static/xlang.package.json":
            raise ValueError(f"unexpected variant path: {name}")
        variant = manifests[base + shared["variants"]["static"]]
        if any(variant[k] != package[k] for k in ("name", "version", "abiVersion", "dependencies")):
            raise ValueError(f"mismatched static variant: {name}")
        # Linux may preload dependencies. The last entry is the local image.
        image = package["loadlibs"][-1]
        if image != "native/" + shared["loadName"] or len(variant["links"]) != 1:
            raise ValueError(f"invalid provider paths: {name}")
        library = "native/static/" + variant["links"][0].removeprefix("./")
        for mode, path, native in [("dynamic", image, shared), ("static", library, variant["native"])]:
            if (native["linkage"] != mode or native["platform"] != platform
                    or native["version"] != package["version"]
                    or base + path not in hashes or hashes[base + path].hex() != native["sha256"]):
                raise ValueError(f"incorrect {mode} provider: {name}")

    result = dict(runtimeSha256=runtime_sha256, platform=platform, packages=len(names),
                  staticVariants=len(static), files=len(hashes))
    if inventory is not None:
        result.update(archiveFiles=file_count, inventorySha256=inventory_hash)
        if peer_inventory is not None:
            result["peerSources"] = parity
    if example_checkout is not None:
        result["checkoutExamples"] = compare_examples(sources, example_checkout)
    if check_guide:
        # A separately delivered guide is outside the kit inventory. Bind the
        # bytes we parse to its own receipt without changing the archive digest.
        if guide_file is not None:
            guide_bytes = guide_file.read_bytes()
        if guide_bytes is None:
            raise ValueError(f"missing guide in archive: {guide}")
        if guide_sha256 is not None and hashlib.sha256(guide_bytes).hexdigest() != guide_sha256.lower():
            raise ValueError("guide SHA-256 mismatch")
        html = guide_bytes.decode("utf-8")
        staged = outputs = revision = None
        if stage_report is not None:
            staged, outputs, revision = check_reports(
                stage_report, run_report, runtime_sha256, platform, hashes, sources, toolchain, manifests)
            result["checkedFiles"] = len(sources)
            if outputs is not None:
                result["verifiedOutputs"] = len(outputs)
        # Earlier releases shared one manual with a platform selector. Require the
        # default commands to match the installed SDK when auditing a specific stage.
        result["guide"] = check_downloads(html, sources, staged=staged, outputs=outputs,
                                          platform=platform if stage_report is not None else None, revision=revision)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--prefix", required=True, help="path containing extlibs/ and examples/ inside the archive")
    parser.add_argument("--platform", choices=("win_x64", "linux_x64"), required=True)
    parser.add_argument("--runtime-sha256", required=True, help="runtimeSha256 from the original kit report")
    parser.add_argument("--inventory", type=Path,
                        help="verify every file against a separate CLI inventory JSON of relative paths and SHA-256")
    parser.add_argument("--example-checkout", type=Path,
                        help="match all packaged XRT examples and helpers to an xlang repository root")
    parser.add_argument("--peer-inventory", type=Path,
                        help="compare every .xl file and the three SDK headers to the other platform inventory")
    guides = parser.add_mutually_exclusive_group()
    guides.add_argument("--guide", help="HTML filename inside the archive root")
    guides.add_argument("--guide-file", type=Path, help="separately distributed HTML guide and its source ZIPs")
    parser.add_argument("--guide-sha256", help="pin the exact HTML bytes to the guide receipt")
    parser.add_argument("--stage-report", type=Path, help="match the CLI, headers and lessons to check_xrt_examples.py")
    parser.add_argument("--run-report", type=Path, help="match guide outputs to a full --reviewed sample run")
    args = parser.parse_args()
    try:
        result = check_tree(args.archive, args.prefix, args.platform, args.runtime_sha256, guide=args.guide,
                            guide_file=args.guide_file, guide_sha256=args.guide_sha256,
                            stage_report=args.stage_report, run_report=args.run_report,
                            inventory=args.inventory, peer_inventory=args.peer_inventory,
                            example_checkout=args.example_checkout)
        print(json.dumps(result))
    except (OSError, ValueError, KeyError, IndexError, TypeError, tarfile.TarError, zipfile.BadZipFile) as error:
        parser.exit(1, f"XRT archive check failed: {error}\n")
