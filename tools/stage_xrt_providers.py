"""Assemble pinned XRT native packages in dependency order in an unpublished kit."""

from graphlib import TopologicalSorter
import os
from pathlib import Path
import subprocess
import sys

from check_xrt_package_inputs import BINDINGS, ROOT, member, read
from eco_packages import digest


def builder(name, xrt, sdk, packages, out, clang):
    """Reuse each package's native ABI, exports and dependency checks."""
    tool = "stage_" + name.replace("-", "_") + "_native.py"
    args = ["--sdk", sdk, "--package-root", packages, "--out", out]
    if name == "xjwt":
        tool = "stage_xjwt_dynamic.py"
        args.append("--with-static")
    elif name.startswith("xws"):
        tool = "stage_xws_native.py"
        args.extend(["--product", name])
    elif name == "xmqtt":
        if clang:
            args.extend(["--static-clang", clang])
    elif name == "xhttp":
        args.append("--source-adapters")
    elif not name.startswith("xhttp-"):
        args.extend(["--host-include", sdk, "--xrt", xrt])
    return [sys.executable, "-B", ROOT / "tools" / tool, *args]


def build_hashes(name, report):
    """Return SDK, dynamic manifest, image, static manifest and archive hashes."""
    if name == "xjwt":
        static = report["staticVariant"]
        return (report["hostXrtHeaderSha256"], report["packageManifestSha256"],
                report["nativeImage"]["sha256"], static["manifest"]["sha256"],
                static["archive"]["sha256"])
    if name == "xmqtt":
        shared, static = report["shared"], report["static"]
        return (report["sdkXrtHeaderSha256"], shared["manifestSha256"], shared["sha256"],
                static["manifestSha256"], static["sha256"])
    return (report["sdkSha256"], report["manifestSha256"], report["imageSha256"],
            report["variantManifestSha256"], report["archiveSha256"])


def verify(package, source, sdk_hash, report):
    """Verify both variants against the audited source and the same builder run."""
    name = package.name
    platform = "win_x64" if os.name == "nt" else "linux_x64"
    main = member(package, "xlang.package.json")
    manifest = read(main)
    shared = manifest["native"]
    alternate = member(package, shared["variants"]["static"])
    variant = read(alternate)
    static = variant["native"]
    identity = ("name", "version", "abiVersion", "dependencies")
    if (source["name"] != name or report["platform"] != platform
            or any(m[key] != source[key] for m in (manifest, variant) for key in identity)
            or any(n["platform"] != platform or n["version"] != source["version"]
                   for n in (shared, static))):
        raise ValueError(f"{name} package identity, dependencies or platform changed")
    if (shared["linkage"] != "dynamic" or not shared["singleton"] or static["linkage"] != "static"
            or len(manifest["loadlibs"]) != 1 or len(variant["links"]) != 1):
        raise ValueError(f"invalid {name} native providers")
    image = member(package, manifest["loadlibs"][0].removeprefix("./"))
    archive = member(alternate.parent, variant["links"][0].removeprefix("./"))
    if (image.name != shared["loadName"]
            or manifest["links"] and manifest["links"] != manifest["loadlibs"]):
        raise ValueError(f"{name} native link and load paths differ")
    actual = (sdk_hash, digest(main), digest(image), digest(alternate), digest(archive))
    if (actual != build_hashes(name, report) or actual[2] != shared["sha256"]
            or actual[4] != static["sha256"]):
        raise ValueError(f"{name} native SDK, manifest or binary mismatch")
    return dict(platform=platform, sdkXrtHeaderSha256=sdk_hash,
                shared=dict(file=image.relative_to(package).as_posix(),
                            sha256=actual[2], manifestSha256=actual[1]),
                static=dict(file=archive.relative_to(package).as_posix(),
                            sha256=actual[4], manifestSha256=actual[3]))


def build_all(inputs, specs, packages, work, xrt, sdk, clang):
    """The compiler supplies XACME. Its source package is already in place."""
    graph = {n: entry["dependencies"] for n, entry in sorted(inputs.items())}
    sdk_hash = digest(member(sdk, "xrt.h"))
    products = {}
    work.mkdir()
    for name in TopologicalSorter(graph).static_order():
        if name == "xacme":
            continue
        source = BINDINGS / name
        if digest(source, binding=True) != specs[name]["sha256"]:
            raise ValueError(f"portable lock mismatch for {name}")
        out = work / name
        command = builder(name, xrt, sdk, packages, out, clang)
        subprocess.run(command, check=True, cwd=ROOT)
        package = packages / name
        report = read(out / ("native-build.json" if name == "xjwt" else "build.json"))
        native = verify(package, read(source / "xlang.package.json"), sdk_hash, report)
        products[name] = dict(sha256=digest(package), native=native,
                              examples=len(list((package / "examples").rglob("*.xl"))))
    if digest(sdk / "xrt.h") != sdk_hash:
        raise ValueError("SDK header changed during native build")
    for name, row in products.items():
        if (digest(BINDINGS / name, binding=True) != specs[name]["sha256"]
                or digest(packages / name) != row["sha256"]):
            raise ValueError(f"{name} changed during native build")
    return products
