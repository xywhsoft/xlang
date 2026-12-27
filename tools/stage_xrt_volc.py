"""Migrate the three legacy Volc source packages to the XRT HTTP client."""

import argparse
import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from check_xrt_package_inputs import BINDINGS, ROOT, member
from stage_xrt_source_package import stage


CLIENT = "xhttp-client"
CORE = "volc.core"
DEPENDENTS = (CORE, "volc.phone", "volc.sts")
HEADER = '#include "../xhttp.client/include/xhttp_client_package.h"'
REPLACEMENT = '#include <xlang_xhttp_client.h>'


LEGACY_IMPORT = "import xhttp.client"
OLD_COMMENT = "// HTTP transport is provided by the declared native dependency."
IMPORT = 'import "xhttp-client" as _volcHttp'
BINDING = "src/volc_core.xl"


def migrate_binding(text):
    # A C dependency supplies symbols. The xlang import also runs the HTTP
    # packages' host initializers before the first dynamic call.
    lines = text.splitlines(keepends=True)
    if (not lines or lines[0].strip() not in (OLD_COMMENT, LEGACY_IMPORT, IMPORT)
            or any(line.lstrip().startswith("import ") for line in lines[1:])):
        raise ValueError("unexpected Volc imports, review local changes")
    lines[0] = lines[0].replace(lines[0].strip(), IMPORT)
    return "".join(lines)


def migrate_source(source):
    lines = source.splitlines(keepends=True)
    matches = [i for i, text in enumerate(lines) if text.strip() in (HEADER, REPLACEMENT)]
    if len(matches) != 1:
        raise ValueError("expected one Volc HTTP include, review local changes")
    index = matches[0]
    lines[index] = lines[index].replace(HEADER, REPLACEMENT)
    # The old client release only starts draining. A worker can still have a
    # live stream after DoSync returns, so keep the engine's creator reference.
    old = """	if ( engine ) {
		(void)xrtNetEngineStop(engine);
		(void)xrtNetEngineDestroy(engine);
	}"""
    updated = """	if ( engine ) {
		/* Let the last network objects retire before joining the workers. */
		while ( xrtNetEngineTryDestroy(engine) == XNET_RETIRE_BUSY ) {
			if ( xrtNetEngineState(engine) == XNET_ENGINE_DESTROYING ) {
				(void)xrtNetEngineDestroy(engine);
				break;
			}
			xrtSleep(1u);
		}
	}"""
    text = "".join(lines)
    if text.count(old) + text.count(updated) != 1:
        raise ValueError("unexpected Volc engine cleanup, review local changes")
    return text.replace(old, updated)


def migrate(legacy, packages):
    """Add to an unpublished tree containing xhttp, xhttp-policy and xhttp-client."""
    metadata = "xlang.package.json"
    client = json.loads(member(packages, CLIENT + "/" + metadata).read_bytes())
    if client["name"] != CLIENT or client["artifact"]["kind"] != "source":
        raise ValueError("expected a staged XRT HTTP client source package")
    versions = {CLIENT: (client["version"], client["abiVersion"])}
    for name in DEPENDENTS:
        src = member(legacy / "extlibs", name, True)
        entry = json.loads(member(src, metadata).read_bytes())
        if (entry["name"] != name or entry["artifact"]["kind"] != "source"
                or len(entry["dependencies"]) != 1):
            raise ValueError(f"unexpected Volc source package: {name}")
        dependency = entry["dependencies"][0]
        required = CLIENT if name == CORE else CORE
        if name == CORE and dependency["name"] == "xhttp.client":
            dependency["name"] = CLIENT
        if (dependency["name"] != required or
                (dependency["version"], dependency["abiVersion"]) != versions[required]):
            raise ValueError(f"{name} requires a different version or ABI of {required}")
        versions[name] = (entry["version"], entry["abiVersion"])
        target = packages / name
        # Keep package documentation and examples. The old development checks
        # assume the previous repository layout and stay with the source SDK.
        def skip_development(root, names):
            ignored = ["test"] if Path(root) == src else []
            for name in names:
                item = Path(root) / name
                if name not in ignored and (item.is_symlink() or not item.resolve().is_relative_to(src.resolve())):
                    raise ValueError(f"linked package member: {item}")
            return ignored

        shutil.copytree(src, target, ignore=skip_development)
        if name == CORE:
            if entry["artifact"].get("xlSources") != [BINDING]:
                raise ValueError("unexpected Volc binding sources")
            binding = member(target, BINDING)
            updated = migrate_binding(binding.read_text(encoding="utf8"))
            binding.write_text(updated, encoding="utf8", newline="\n")
            code = member(target, "x_volc_core_native.c")
            text = migrate_source(code.read_text(encoding="utf8"))
            code.write_text(text, encoding="utf8", newline="\n")
            (target / metadata).write_text(json.dumps(entry, indent=4, ensure_ascii=False) + "\n",
                                           encoding="utf8", newline="\n")
        for field in ("xlSources", "cSources"):
            for relative in entry["artifact"].get(field, []):
                member(target, relative)
        for relative in entry["artifact"].get("includeDirs", []):
            member(target, relative, True)
    return DEPENDENTS


def assemble(legacy, out):
    if out.exists() or out.is_symlink():
        raise ValueError("choose a new output directory")
    for directory in (legacy, BINDINGS, ROOT / "release"):
        if out.resolve().is_relative_to(directory.resolve()):
            raise ValueError("stage outside source and release directories")
    out.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=out.parent, prefix=".volc-") as scratch:
        packages = Path(scratch) / "extlibs"
        for name in ("xhttp", "xhttp-policy", CLIENT):
            stage(name, packages)
        migrate(legacy, packages)
        if out.exists() or out.is_symlink():
            raise FileExistsError(out)
        packages.rename(out)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--legacy-sdk", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True, help="fresh extlibs directory")
    args = parser.parse_args()
    try:
        assemble(args.legacy_sdk, args.out)
    except (OSError, KeyError, ValueError) as error:
        parser.exit(1, f"Volc migration failed: {error}\n")
    print("Staged Volc core, phone and STS with the XRT HTTP client")
