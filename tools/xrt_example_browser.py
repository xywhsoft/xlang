"""Build an offline searchable example and declaration browser from a checked XRT kit."""

import argparse
from base64 import b64encode
import hashlib
from io import BytesIO
import json
from pathlib import Path
import re
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

from check_xrt_package_inputs import ROOT, digest, member, read
from check_xrt_sample_runs import CASES
from eco_packages import digest as tree_hash
from xrt_example_guide import FIRST, example_layout, example_sources
from xrt_example_outputs import reviewed_programs
from xrt_example_practice import exercises


def declarations(sdk, catalog, packages):
    metadata = catalog["extensionCatalog"]
    if (sorted(packages) != sorted(metadata["packages"])
            or metadata["runtimeSha256"] != digest(member(sdk, "xlc.dll" if sdk.name == "win_x64" else "libxlc.so"))):
        raise ValueError("catalog and checked kit need the same packages and compiler")
    prefix = f"release/{sdk.name}/"
    lines = {}
    for path, sha in metadata["inputs"].items():
        if not path.startswith(prefix + "extlibs/"):
            raise ValueError(f"unexpected catalog path: {path}")
        file = member(sdk, path[len(prefix):])
        if digest(file) != sha:
            raise ValueError(f"catalog input changed: {path}")
        lines[path] = len(file.read_text(encoding="utf-8-sig").splitlines())

    entries = [row for row in catalog["entries"] if row["category"] == "extension"]
    imports = {row["module"]: row["signature"] for row in entries if row["kind"] == "module"}
    if (set(imports) != set(packages) or sum(r["kind"] == "module" for r in entries) != len(packages)
            or len({row["id"] for row in entries}) != len(entries)):
        raise ValueError("incomplete or repeated extension declarations")
    rows = []
    for row in entries:
        name, path, line = row["module"], row["source"], row["sourceLine"]
        if (not path.startswith(f"{prefix}extlibs/{name}/") or not 1 <= line <= lines.get(path, 0)
                or "import " + row["requiredImport"] != imports[name]):
            raise ValueError(f"invalid source or import: {row['id']}")
        rows.append([name, row["name"], row["kind"], row["signature"], path[len(prefix):], line])
    return imports, rows


def source_archive(sources, contents):
    """Keep relative imports intact, including those across package boundaries."""
    archive = BytesIO()
    with ZipFile(archive, "w") as output:
        for key in sources:
            if not re.fullmatch(r"x[a-z0-9-]+/examples/(?:[a-zA-Z0-9_-]+/)*[a-zA-Z0-9_-]+\.xl", key):
                raise ValueError(f"unexpected example archive path: {key}")
            # Explicit metadata makes the download independent of host and build time.
            item = ZipInfo(key, date_time=(1980, 1, 1, 0, 0, 0))
            item.create_system = 3
            item.external_attr = 0o100644 << 16
            output.writestr(item, contents[key], compress_type=ZIP_DEFLATED)
    return b64encode(archive.getvalue()).decode("ascii")


# Use the same short, local programs as docs/xrt-quick-start.md. Earlier
# compatible kits may only include the original first exercise of a package.
QUICK_START = {
    "xacme": "find_provider",
    "xhttp": "append_query_safely",
    "xmail": "inspect_message",
    "xws-client": "check_subprotocol",
    "xws-server": "check_subprotocol",
}


def starter_paths(programs):
    selected = []
    for name, (stem, _) in sorted(CASES.items()):
        folder = f"extlibs/{name}/examples/"
        original = folder + stem + ".xl"
        choice = folder + QUICK_START.get(name, stem) + ".xl"
        if choice not in programs:
            choice = original
        if choice not in programs or programs[choice] is None:
            raise ValueError(f"missing runnable starter for {name}")
        selected.append(choice)
    return selected


def collect(stage, catalog, platform):
    checks = read(stage / "report.json")
    sdk = stage / platform
    packages = checks["packages"]
    if (packages.keys() != CASES.keys() or checks["passed"] != checks["total"]
            or checks["total"] != len(checks["examples"]) or not checks["combinedImports"]["passed"]
            or checks["extlibsSha256"] != tree_hash(sdk / "extlibs")):
        raise ValueError("expected a complete, unchanged XRT kit from check_xrt_examples.py")
    for path, sha in checks["toolchain"].items():
        if digest(member(sdk, path)) != sha:
            raise ValueError(f"compiler changed: {path}")
    products = {name: dict(examples=row["count"], native=row.get("static")) for name, row in packages.items()}
    files, includes, helpers, counts = example_layout(sdk / "extlibs", products)
    if (counts != checks["exampleCounts"]
            or set(checks["examples"]) != {"extlibs/" + key for key in files}):
        raise ValueError("incomplete example inventory")
    imports, symbols = declarations(sdk, read(catalog), packages)
    programs = {}
    for name, stem, expected in reviewed_programs(checks, packages):
        if not re.fullmatch(r"[a-zA-Z0-9_/-]+", stem):
            raise ValueError(f"unexpected example path: {stem}")
        programs[f"extlibs/{name}/examples/{stem}.xl"] = expected
    guide = {}
    for name, (starter, expected) in CASES.items():
        rows = [(starter, FIRST[name], expected), *exercises(name, starter)]
        for order, (stem, description, output) in enumerate(rows, start=1):
            key = f"extlibs/{name}/examples/{stem}.xl"
            if programs[key] != output:
                raise ValueError(f"guide output changed: {key}")
            guide[key] = (order, description)
    if set(programs) != {"extlibs/" + key for key in files.keys() - helpers}:
        raise ValueError("reviewed outputs differ from the example guide")
    examples = []
    contents = {}
    for path, item in sorted(checks["examples"].items()):
        raw = member(sdk, path).read_bytes()
        name = path.split("/")[1]
        if (name not in packages or not path.startswith(f"extlibs/{name}/examples/") or not path.endswith(".xl")
                or not item["passed"] or hashlib.sha256(raw).hexdigest() != item["sha256"]
                or item["role"] != ("program" if path in programs else "support")):
            raise ValueError(f"example source or role changed: {path}")
        order, description = guide.get(path, (0, ""))
        contents[path.removeprefix("extlibs/")] = raw
        examples.append([name, path, order, description, programs.get(path), raw.decode("utf-8-sig")])
    bundles = {}
    for path in programs:
        sources = example_sources(path.removeprefix("extlibs/"), includes)
        bundles[path] = [sources, source_archive(sources, contents)]
    return dict(revision=checks["revision"], platform=platform, imports=imports, examples=examples,
                symbols=symbols, bundles=bundles, starters=starter_paths(programs))


def render(template, data):
    if template.count("@@DATA@@") != 1:
        raise ValueError("expected one browser data slot")
    # The script element must not end when an example contains literal HTML.
    payload = json.dumps(data, ensure_ascii=False, separators=(",", ":")).replace("<", "\\u003c")
    return template.replace("@@DATA@@", payload)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, required=True, help="checked directory containing report.json")
    parser.add_argument("--catalog", type=Path, required=True, help="matched IDE commands.json")
    parser.add_argument("--platform", choices=("win_x64", "linux_x64"), required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    try:
        out = args.out.resolve()
        if (out.suffix.lower() != ".html" or out.is_relative_to(args.stage.resolve())
                or out.is_relative_to((ROOT / "release").resolve())):
            raise ValueError("choose a new .html outside the checked kit and release")
        data = collect(args.stage.resolve(), args.catalog, args.platform)
        template = Path(__file__).with_suffix(".html").read_text(encoding="utf-8")
        html = render(template, data)
        with out.open("x", encoding="utf-8", newline="\n") as f:
            f.write(html)
        print(f"{len(data['examples'])} files, {len(data['symbols'])} declarations, SHA256 {digest(out)}")
    except (OSError, KeyError, IndexError, TypeError, ValueError) as error:
        parser.exit(1, f"XRT example browser failed: {error}\n")


if __name__ == "__main__":
    main()
