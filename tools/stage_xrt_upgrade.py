"""Stage a fresh global extlibs and examples replacement. Never install in place."""

import argparse
from hashlib import sha256
from pathlib import Path
import re
import shutil
from tempfile import TemporaryDirectory

from check_xrt_http_c import FILES as HTTP_C
from check_xrt_package_inputs import ROOT, member, read
from eco_packages import XRT_BINDINGS, digest
from stage_xrt_distribution import example_bytes, save
from stage_xrt_examples import COMPANIONS, IMPORTS, REWRITES, stage as stage_examples
from stage_xrt_volc import DEPENDENTS, migrate as migrate_volc


RETIRED = frozenset({
    "crontab", "mqtt", "redis", "xhttp.body", "xhttp.body_async", "xhttp.body_codec",
    "xhttp.body_decode", "xhttp.body_file", "xhttp.body_stream", "xhttp.client",
    "xhttp.form_data", "xhttp.multipart", "xhttp.protocol",
})
REPLACED = frozenset(XRT_BINDINGS) | RETIRED
MANAGED = REPLACED | set(DEPENDENTS)


# Known originals, after normalizing the line endings.
LEGACY_HTTP_C = {
    "stdlib_http_client_c.c": "e4af323ce3de4508029363bd904bf00c575f5482ab21b06190e55e7ce09b7081",
    "stdlib_http_server_c.c": "d20da880f8a7ceec9725d211bd90aaee781f8bb89a7a90b3c69ff7608f02d678",
    "stdlib_query_c.c": "890476abc4f3b5b1a77cb78808301ab82a49a697bd005a590413ddf0f32cdf5f",
    "stdlib_url_c.c": "75af9a408452f24fb638817a4980b10a3d7db46f070149413a3dbb9f57a18947",
}


def check_http_c(legacy, incoming):
    """Do not silently overwrite a locally adapted C example or helper."""
    for name in HTTP_C:
        new = member(incoming, name).read_text(encoding="utf-8-sig")
        old = legacy / name
        if not old.exists():
            continue
        text = member(legacy, name).read_text(encoding="utf-8-sig")
        if text != new and sha256(text.encode("utf8")).hexdigest() != LEGACY_HTTP_C.get(name):
            raise ValueError(f"review locally modified HTTP example {name}")


def index(root):
    entries = {}
    for file in sorted(root.glob("*/xlang.package.json")):
        record = read(file)
        if record["name"] != file.parent.name:
            raise ValueError(f"package name differs from directory: {file}")
        entries[record["name"]] = record
    return entries


def mismatches(packages):
    """Keep pre-existing issues visible even when unrelated to the XRT changes."""
    result = []
    for name, entry in packages.items():
        for spec in entry.get("dependencies", []):
            peer = packages.get(spec["name"])
            if not peer or any(peer[key] != spec[key] for key in ("version", "abiVersion")):
                actual = {k: peer[k] for k in ("version", "abiVersion")} if peer else None
                result.append(dict(package=name, required=spec, actual=actual))
    return result


def check_graph(before, after):
    pending = mismatches(after)
    previous = mismatches(before)
    for issue in pending:
        if (issue not in previous or issue["package"] in MANAGED
                or issue["required"]["name"] in MANAGED):
            raise ValueError(f"unresolved dependency after migration: {issue}")
    return pending


def check_additions(rows, source, installed):
    """Accept only new course files that agree with the repository and have a free slot."""
    authored = ROOT / "examples/learn"
    catalog = read(authored / "catalog.json")
    expected = {row["path"]: row for row in catalog["lessons"]}
    if len(expected) != len(catalog["lessons"]):
        raise ValueError("duplicate lesson path in source catalog")
    occupied = {p.relative_to(installed).as_posix().casefold() for p in installed.rglob("*")}
    for row in rows:
        key = row["path"]
        if expected.get(key) != row:
            raise ValueError(f"unreviewed new XRT lesson: {key}")
        files = [(Path(key).parent / extra).as_posix() for extra in row.get("files", [])]
        for name in [key, *files]:
            kit_file = member(source, name)
            if kit_file.read_bytes() != example_bytes(member(authored, name)):
                raise ValueError(f"new XRT lesson content differs: {name}")
            if name.casefold() in occupied:
                raise ValueError(f"new XRT lesson would overwrite an existing file: {name}")


def merge_catalog(old, updates, *, source=None, installed=None):
    """Preserve existing order and unrelated metadata. Add verified lessons in kit order."""
    if old["schema"] != updates["schema"]:
        raise ValueError("incompatible lesson catalog schema")
    rows = {r["path"]: r for r in updates["lessons"]}
    paths = {r["path"] for r in old["lessons"]}
    occupied = {key.casefold() for key in paths}
    if (len(occupied) != len(old["lessons"])
            or len({key.casefold() for key in rows}) != len(updates["lessons"])):
        raise ValueError("duplicate lesson path")
    targets = {r["path"] for r in old["lessons"] if r.get("extension", {}).get("name") in REPLACED}
    missing = targets - rows.keys()
    conflicts = {key for key in rows if key.casefold() in occupied and key not in targets}
    if missing or conflicts:
        raise ValueError(f"review changed XRT lessons: {sorted(missing | conflicts)}")
    if any(row.get("extension", {}).get("name") not in XRT_BINDINGS for row in rows.values()):
        raise ValueError("unknown migrated lesson package")
    additions = [row for key, row in rows.items() if key not in paths]
    if additions:
        if source is None or installed is None:
            raise ValueError("review changed XRT lessons before adding files")
        check_additions(additions, source, installed)
    merged = [rows.get(row["path"], row) for row in old["lessons"]]
    return {**old, "lessons": merged + additions}


def rewrite_index(path, text):
    path.write_text(text.rstrip() + "\n", encoding="utf8", newline="\n")


CHAPTER_STAMP = "<!-- stage_xrt_upgrade: generated lesson index -->"


def install_lesson_indexes(source, target):
    """Keep chapter guides from the full SDK, including their non-XRT lessons."""
    index = (source / "README.md").read_text(encoding="utf8")
    for page in sorted((source / "extlibs").glob("*/README.md")):
        key = page.relative_to(source)
        dest = target / key
        dest.parent.mkdir(parents=True, exist_ok=True)
        if dest.exists() and not dest.read_bytes().startswith(CHAPTER_STAMP.encode()):
            # A shared chapter (for example xacme) can also document PKCS or TOTP.
            dest = dest.with_name("XRT.md")
            if dest.exists() and not dest.read_bytes().startswith(CHAPTER_STAMP.encode()):
                raise ValueError(f"review existing chapter index before replacing {dest}")
            index = index.replace(f"({key.as_posix()})", f"({key.with_name(dest.name).as_posix()})")
        text = page.read_text(encoding="utf8").replace("(../../README.md)", "(../../XRT.md)")
        rewrite_index(dest, CHAPTER_STAMP + "\n" + text)
    rewrite_index(target / "XRT.md", index)


def examples(kit, legacy, runtime, report):
    source = kit / "examples"
    target = runtime / "examples"
    check_http_c(legacy / "examples/http_apps", source / "http_apps")
    shutil.copytree(legacy / "examples", target)
    catalog = Path("learn/catalog.json")
    updates = read(source / catalog)
    if len(updates["lessons"]) != report["lessons"]:
        raise ValueError("kit lesson count changed")
    merged = merge_catalog(read(target / catalog), updates,
                           source=source / "learn", installed=target / "learn")
    save(target / catalog, merged)
    # The input SDK may have changed since the kit was assembled.
    with TemporaryDirectory(dir=runtime.parent) as scratch:
        staged = Path(scratch) / "extlibs"
        stage_examples(legacy, staged)
        for item in report["migrated"] + report["companions"]:
            if member(source / "extlibs", item).read_bytes() != member(staged, item).read_bytes():
                raise ValueError(f"kit example differs from the current migration of {item}")
    for row in updates["lessons"]:
        member(source / "learn", row["path"])
        spec = row["extension"]
        package = read(runtime / "extlibs" / spec["name"] / "xlang.package.json")
        if (spec["name"] != package["name"] or spec["version"] != package["version"]
                or spec.get("abiVersion", package["abiVersion"]) != package["abiVersion"]):
            raise ValueError(f"lesson dependency changed for {row['path']}")
    install_lesson_indexes(source / "learn", target / "learn")
    for path in source.rglob("*"):
        key = path.relative_to(source)
        if not path.is_file() or key == catalog:
            continue
        if key == Path("learn/README.md") or key.match("learn/extlibs/*/README.md"):
            continue
        if key == Path("README.md"):
            key = key.with_name("XRT.md")
        dest = target / key
        dest.parent.mkdir(parents=True, exist_ok=True)
        if key == Path("XRT.md"):
            rewrite_index(dest, path.read_text(encoding="utf8").replace("(learn/README.md)", "(learn/XRT.md)"))
        elif key.parent == Path("packages") and key.suffix == ".md":
            rewrite_index(dest, path.read_text(encoding="utf8").replace("(../README.md)", "(../XRT.md)"))
        else:
            shutil.copyfile(path, dest)
    for folder in (target, target / "learn"):
        path = folder / "README.md"
        text = path.read_text(encoding="utf-8-sig")
        if folder == target:
            text = re.sub(r"\d+ 个扩展库的一包一例", "按类别组织的扩展库范例", text)
        if "](XRT.md)" not in text:
            text += "\n\n[查看 XRT 扩展范例](XRT.md)\n"
        rewrite_index(path, text)
    runner = target / "extlibs/run_extlibs.bat"
    if runner.is_file():
        data = runner.read_bytes()
        runner.write_bytes(data.replace(b"redis.xl redis xr_encode", b"redis.xl redis xl6RedisEncode"))
    return len(merged["lessons"])


def upgrade(legacy, kit, out):
    """Build an isolated replacement for the two global directories only."""
    legacy, kit = legacy.resolve(), kit.resolve()
    if out.exists() or out.is_symlink():
        raise ValueError("choose a fresh output directory")
    if any(out.resolve().is_relative_to(path) for path in (legacy, kit, ROOT / "release")):
        raise ValueError("stage outside the input SDK, kit and release tree")
    report = read(kit / "report.json")
    source = kit / "runtime"
    if (report["packages"].keys() != set(XRT_BINDINGS)
            or set(report["migrated"]) != IMPORTS.keys() | REWRITES.keys()
            or set(report.get("httpC", [])) != set(HTTP_C)
            or set(report["companions"]) != COMPANIONS.keys()
            or digest(source) != report["runtimeSha256"]):
        raise ValueError("use a complete XRT kit built with --legacy-sdk")
    if report["packages"].get("xllm-session", {}).get("native"):
        from check_xllm_host import check_session_contract
        check_session_contract(source / "extlibs")
    if report["packages"].get("xwork", {}).get("native"):
        from check_xwork import check_work_contract
        check_work_contract(source / "extlibs")
    old_root = legacy / "extlibs"
    previous = index(old_root)
    source_hashes = {name: digest(legacy / name) for name in ("examples", "extlibs")}
    out.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=out.parent, prefix=".xrt-upgrade-") as scratch:
        result = Path(scratch) / "upgrade"
        runtime = result / "runtime"
        root = runtime / "extlibs"
        root.mkdir(parents=True)
        kept = {}
        for entry in old_root.iterdir():
            if entry.name in MANAGED:
                if entry.name not in previous:
                    raise ValueError(f"unrecognized directory in package slot {entry.name}")
                continue
            dest = root / entry.name
            if entry.is_dir():
                shutil.copytree(entry, dest)
            else:
                shutil.copy2(entry, dest)
            if entry.name in previous:
                kept[entry.name] = digest(entry)
        for name, row in report["packages"].items():
            shutil.copytree(member(source / "extlibs", name, True), root / name)
            if digest(root / name) != row["sha256"]:
                raise ValueError(f"changed kit package {name}")
        migrate_volc(legacy, root)
        current = index(root)
        if current.keys() != kept.keys() | set(XRT_BINDINGS) | set(DEPENDENTS):
            raise ValueError("unexpected package set after migration")
        pending = check_graph(previous, current)
        count = examples(source, legacy, runtime, report)
        path = root / "README.md"
        if path.is_file():
            lines = path.read_text(encoding="utf-8-sig").splitlines()
            old = tuple(f"- `{k}`" for k in set(XRT_BINDINGS) | RETIRED)
            text = "\n".join(line for line in lines if not line.startswith(old))
            if "](../examples/XRT.md)" not in text:
                text += "\n\n[25 个 XRT 扩展包及范例](../examples/XRT.md)\n"
            rewrite_index(path, text)
        if any(digest(root / k) != h for k, h in kept.items()):
            raise ValueError("unrelated package changed")
        if (any(digest(legacy / k) != h for k, h in source_hashes.items())
                or digest(source) != report["runtimeSha256"]):
            raise ValueError("inputs changed during upgrade")
        native_sdks = {
            name: {key: row["native"][key] for key in ("platform", "sdkXrtHeaderSha256")}
            for name, row in report["packages"].items() if "native" in row
        }
        summary = dict(revision=report["revision"], kitSha256=report["runtimeSha256"],
                       nativeSdks=native_sdks,
                       oldTreeSha256=source_hashes, runtimeSha256=digest(runtime),
                       original=len(previous), total=len(current), lessons=count,
                       retired=sorted(previous.keys() & RETIRED),
                       replaced=sorted(previous.keys() & set(XRT_BINDINGS)),
                       added=sorted(current.keys() - previous.keys()),
                       migrated=list(DEPENDENTS), preservedSha256=kept,
                       unrelatedDependencyIssues=pending)
        save(result / "report.json", summary)
        if out.exists() or out.is_symlink():
            raise FileExistsError(out)
        result.rename(out)
    return summary


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--legacy-sdk", required=True, type=Path)
    parser.add_argument("--kit", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    try:
        result = upgrade(args.legacy_sdk, args.kit, args.out)
    except (KeyError, OSError, ValueError) as error:
        parser.exit(1, f"XRT migration failed: {error}\n")
    print(f"{result['original']} -> {result['total']} global packages, {result['lessons']} lessons, "
          f"{len(result['unrelatedDependencyIssues'])} pre-existing dependency issues")
