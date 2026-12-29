"""Assemble pinned XRT native packages in dependency order in an unpublished kit."""

from graphlib import TopologicalSorter
import os
import re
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


def provider_image(package, manifest, platform, *, linked=None):
    """Resolve the package's own image, checking any Linux dependency preloads.

    stage_xrt_native emits deferred peers first and the local image last.
    Derive all permitted sibling paths from the declared dependencies. Never
    resolve an arbitrary ../ path from loadlibs. At build time linkedImages
    also identifies the exact set of peers with a direct native dependency.
    """
    loads = manifest["loadlibs"]
    if not isinstance(loads, list) or not loads:
        raise ValueError(f"missing {package.name} load list")
    image = member(package, loads[-1].removeprefix("./"))
    if image.name != manifest["native"]["loadName"] or (manifest["links"] and manifest["links"] != loads):
        raise ValueError(f"{package.name} native link and load paths differ")
    if platform != "linux_x64" or (not loads[:-1] and not linked):
        if len(loads) != 1:
            raise ValueError(f"unexpected {package.name} dependency preloads")
        return image

    expected = []
    for spec in manifest["dependencies"]:
        name = spec["name"]
        if not re.fullmatch(r"x[a-z0-9]+(?:-[a-z0-9]+)*", name):
            raise ValueError(f"invalid provider name {name}")
        peer = member(package.parent, name, directory=True)
        data = read(member(peer, "xlang.package.json"))
        if any(data[key] != spec[key] for key in ("name", "version", "abiVersion")):
            raise ValueError(f"mismatched dependency {name}")
        native = data.get("native")
        if not native or data["links"]:
            continue
        if linked is not None and native["loadName"] not in linked:
            continue
        if (native["platform"] != platform or native["linkage"] != "dynamic"
                or not native["singleton"] or not data["loadlibs"]):
            raise ValueError(f"invalid deferred dependency {name}")
        entry = member(peer, data["loadlibs"][-1].removeprefix("./"))
        preload = f"../{name}/{entry.relative_to(peer).as_posix()}"
        if linked is None and preload not in loads[:-1]:
            continue
        if (entry.name != native["loadName"] or digest(entry) != native["sha256"]
                or linked is not None and linked[entry.name] != native["sha256"]):
            raise ValueError(f"deferred dependency image mismatch for {name}")
        expected.append(preload)
    if expected != loads[:-1] or (expected and manifest["links"]):
        raise ValueError(f"unexpected {package.name} dependency preloads")
    return image


def verify(package, source, sdk_hash, report, *, platform=None):
    """Check both variants for the host build or an explicitly selected offline target."""
    name = package.name
    # The caller selects the expected target independently of the submitted
    # manifests and report. Native builds must still match the current host.
    if platform is None:
        platform = "win_x64" if os.name == "nt" else "linux_x64"
    elif platform not in ("win_x64", "linux_x64"):
        raise ValueError(f"unsupported XRT provider platform: {platform!r}")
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
            or len(variant["links"]) != 1):
        raise ValueError(f"invalid {name} native providers")
    image = provider_image(package, manifest, platform, linked=report.get("linkedImages", {}))
    archive = member(alternate.parent, variant["links"][0].removeprefix("./"))
    actual = (sdk_hash, digest(main), digest(image), digest(alternate), digest(archive))
    if (actual != build_hashes(name, report) or actual[2] != shared["sha256"]
            or actual[4] != static["sha256"]):
        raise ValueError(f"{name} native SDK, manifest or binary mismatch")
    return dict(platform=platform, sdkXrtHeaderSha256=sdk_hash,
                shared=dict(file=image.relative_to(package).as_posix(),
                            sha256=actual[2], manifestSha256=actual[1]),
                static=dict(file=archive.relative_to(package).as_posix(),
                            sha256=actual[4], manifestSha256=actual[3]))


def build_all(inputs, specs, packages, work, xrt, sdk, clang, *, gcov=False):
    """The compiler supplies XACME. Its source package is already in place."""
    from stage_xrt_native import hosted_templates

    _, templates = hosted_templates()
    # A source-only kit does not require the archived native interface list.
    if "xhttp-server" in inputs:
        from stage_xhttp_server_native import server_baseline

        _, server_sha = server_baseline()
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
        if gcov:
            command.append("--gcov")
        subprocess.run(command, check=True, cwd=ROOT)
        package = packages / name
        report = read(out / ("native-build.json" if name == "xjwt" else "build.json"))
        if name == "xhttp-server" and report.get("preflightSha256") != server_sha:
            raise ValueError("xhttp-server built with a different native preflight")
        if report.get("gcov", False) != gcov:
            raise ValueError(f"{name} coverage profile mismatch")
        if "templates" in report and report["templates"] != templates:
            raise ValueError(f"{name} built with different XRT host templates")
        native = verify(package, read(source / "xlang.package.json"), sdk_hash, report)
        products[name] = dict(sha256=digest(package), native=native,
                              examples=len(list((package / "examples").rglob("*.xl"))))
    if "xhttp-server" in inputs and server_baseline()[1] != server_sha:
        raise ValueError("xhttp-server native preflight changed during native build")
    if hosted_templates()[1] != templates:
        raise ValueError("XRT host templates changed during native build")
    if digest(sdk / "xrt.h") != sdk_hash:
        raise ValueError("SDK header changed during native build")
    for name, row in products.items():
        if (digest(BINDINGS / name, binding=True) != specs[name]["sha256"]
                or digest(packages / name) != row["sha256"]):
            raise ValueError(f"{name} changed during native build")
    return products
