"""Assemble a locked, offline source package group. No project build scripts run."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import shutil
import tempfile

from eco_abi import INT64_INPUTS, adapt_int64
from eco_inventory import ROOT, MANIFEST, TARGETS, closure, installed, read, sha
from runtime_layout import runtime_directory

DEFAULT = ROOT / "dev/extlibs/portable.lock.json"
SUPPORT = ("_common", "xlang_extlib_error.h", "xlang_extlib_runtime.h")
# Explanations only for absent implementations. An explicit target package wins.
UNAVAILABLE = {
    "clipboard": "this SDK provides only the Win32 clipboard. Install a target clipboard service",
    "com": "Windows COM requires win_x64",
    "op": "Windows automation requires win_x64",
    "uia": "Windows UI Automation requires win_x64",
    "yaml": "this package needs a target libyaml implementation, the Windows DLL is incompatible",
    "freetype": "install target FreeType libraries, the Windows DLL is incompatible",
}
# Each group has an executable test/eco/<group>.xl. Keep the original
# package suite separate so additions cannot hide an existing regression.
GROUPS = {
    "portable": "pkg.math sqlite lz4 stb_image csv cbor toml zstd crc32 xxhash zip".split(),
    "markup": "xml.dom xml.etree xml.sax ini json5 json.patch bson msgpack".split(),
    "archive": "tar gzip bz2 lzma snappy brotli miniz".split(),
    "media": "stb_image stb_image_resize2 stb_image_write stb_truetype color qr".split(),
    "http": ["xhttp"],
    "utility": "semver units money statistics diff dotenv xregex slugify shellwords geohash fuzzy".split(),
}
# Read these from the repository when assembling from a host SDK. Its
# native packages can have older interfaces or be absent altogether.
NETWORK = ("xhttp", "xhttp-policy", "xhttp-client", "xws", "xws-client", "xws-group")
XRT_GROUPS = {
    "identity": ["xacme", "xjwt", "xoauth2"],
    "mail": ["xmail", "ximap", "xpop3", "xsmtp"],
    "dispatch": ["xcron", "xrpc"],
    "servers": ["xhttp-server", "xws-server"],
    "transport": ["xssh", "xrudp", "xtp"],
    "agents": ["xllm", "xllm-session", "xwork"],
}
XRT_BINDINGS = (*NETWORK, "xmqtt", "xredis", *(n for group in XRT_GROUPS.values() for n in group))
BINDINGS = (*XRT_BINDINGS, "appstorage", "xhttp-download", "xhttp-transfer", "appdb")
GROUPS.update(XRT_GROUPS)
GROUPS.update(
    network=list(NETWORK),
    storage=["appstorage"],
    download=["xhttp-download"],
    transfer=["xhttp-transfer"],
    appdb=["appdb"],
    wire="dns ntp xmqtt coap mdns ftp modbus canbus".split(),
    services="xredis memcached nsq prometheus influxdb etcd".split(),
    feed="rss sitemap html5 css plist ical vcard md4c".split(),
)
INITIAL = sorted({name for group in GROUPS.values() for name in group})
BINARY = {".exe", ".dll", ".so", ".a", ".lib", ".o", ".obj", ".pdb", ".dylib", ".def"}
KEY = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_.-]*")


def binding_bytes(root, path):
    """Use LF for repository text. Preserve pinned upstream inputs and opaque data."""
    relative = path.relative_to(root)
    raw = path.read_bytes()
    # checkpoint-examples.json and the Git rules are authored here. The
    # adjacent XRT headers, snapshot metadata and notices are byte-pinned.
    if path.name != ".gitattributes" and relative.as_posix() != "vendor/checkpoint-examples.json":
        if relative.parts[0] in ("vendor", "upstream") or relative.as_posix() == "include/xllm_time.h":
            return raw
        if path.suffix not in (".xl", ".c", ".h", ".inc", ".S", ".md", ".json", ".py"):
            return raw
    return raw if b"\0" in raw else raw.replace(b"\r\n", b"\n")


def digest(path, *, binding=False):
    if path.is_symlink() or not path.exists():
        raise ValueError(f"absent or symbolic input {path}")
    if path.is_file():
        return sha(path)
    h = hashlib.sha256()
    for p in sorted(path.rglob("*"), key=lambda p: p.relative_to(path).as_posix()):
        if p.is_symlink() or getattr(p, "is_junction", lambda: False)():
            raise ValueError(f"linked input {p}")
        if p.is_file():
            h.update(p.relative_to(path).as_posix().encode("utf8") + b"\0")
            if binding:
                h.update(hashlib.sha256(binding_bytes(path, p)).digest())
            else:
                h.update(bytes.fromhex(sha(p)))
    return h.hexdigest()


def checked_file(base, name):
    item = PurePosixPath(name)
    if not name or "\\" in name or ":" in name or item.is_absolute() or ".." in item.parts:
        raise ValueError(f"invalid source path {name}")
    p = base / name
    if not p.is_file() or base.resolve() not in p.resolve().parents:
        raise ValueError(f"missing or external source {p}")
    return name


def select(base, target, profile, capabilities):
    """Materialize an author's platform overlay. Language API and graph are immutable."""
    package = read(base / MANIFEST)
    recipe = read(base / "xlang.targets.json")
    if recipe.get("format") != "xlang-targets-1" or target not in TARGETS:
        raise ValueError("unknown recipe or target")
    valid = []
    for item in recipe["implementations"]:
        if set(item) - {"target", "profiles", "requires", "provides", "cSources", "systemLibraries",
                        "minApi", "links", "loadlibs", "includeDirs", "activityProvider"}:
            raise ValueError("unsupported overlay field")
        for key in ("profiles", "requires", "provides", "systemLibraries", "links", "loadlibs", "cSources", "includeDirs"):
            if not isinstance(item.get(key, []), list) or not all(isinstance(s, str) and s for s in item.get(key, [])):
                raise ValueError(f"expected string list for {key}")
        if item["target"] == target and profile in item.get("profiles", [profile]) and \
                set(item.get("requires", [])).issubset(capabilities):
            valid.append(item)
    if len(valid) != 1:
        raise ValueError(f"{package['name']} needs exactly one implementation for {target}/{profile}, got {len(valid)}")
    chosen = valid[0]
    libs = chosen.get("systemLibraries", [])
    if not all(KEY.fullmatch(s) for s in libs):
        raise ValueError("invalid system library")
    for folder in chosen.get("includeDirs", []):
        path = base / folder
        if not path.is_dir() or base.resolve() not in path.resolve().parents:
            raise ValueError(f"invalid include directory {folder}")
    artifact = package["artifact"]
    artifact.pop("cSourceGroups", None)
    artifact["cSources"] = [checked_file(base, n) for n in chosen.get("cSources", [])]
    artifact["includeDirs"] = chosen.get("includeDirs", [])
    package["links"] = libs + [checked_file(base, n) for n in chosen.get("links", [])]
    package["loadlibs"] = [checked_file(base, n) for n in chosen.get("loadlibs", [])]
    native = package.get("native", {})
    if native.get("singleton") or native.get("variants"):
        raise ValueError("singleton and static/dynamic variants need explicit target manifests")
    package["native"] = dict(platform=target, features=chosen.get("provides", []), profile=profile)
    for key in ("minApi", "activityProvider"):
        if key in chosen:
            package["native"][key] = chosen[key]
    return package


def package_root(base, bindings, name):
    return (bindings if bindings and name in BINDINGS else base) / name


def make_lock(base, roots, bindings=None):
    manifests = installed(base)
    if bindings:
        # Never use a host fallback for a missing binding, even transitively.
        for name in BINDINGS:
            manifests.pop(name, None)
            manifest = bindings / name / MANIFEST
            if manifest.is_file():
                data = read(manifest)
                if data["name"] != name:
                    raise ValueError(f"wrong package identity at {manifest}")
                manifests[name] = data
    group = closure(manifests, roots)
    records = {}
    for name, data in group.items():
        source = package_root(base, bindings, name)
        native = data.get("native", {})
        if not KEY.fullmatch(name) or data.get("links") or data.get("loadlibs") or any(
                native.get(k) for k in ("platform", "variants", "singleton", "minApi", "profile")):
            raise ValueError(f"{name} requires a target implementation")
        if (source / "xlang.targets.json").exists() or any(
                p.suffix.lower() in BINARY or ".so." in p.name for p in source.rglob("*")):
            raise ValueError(f"target-specific files in {name}")
        a = data["artifact"]
        for s in a.get("cSources", []) + a.get("xlSources", []) + [g["source"] for g in a.get("cSourceGroups", [])]:
            checked_file(source, s)
        notices = [p.relative_to(source).as_posix() for p in source.rglob("*")
                   if p.is_file() and p.name.lower().startswith(("license", "notice", "copying", "vendor"))]
        records[name] = dict(version=data["version"], abi=data["abiVersion"],
                             sha256=digest(source, binding=bool(bindings and name in BINDINGS)),
                             dependencies=data.get("dependencies", []), notices=sorted(notices))
    return dict(format="xlang-portable-1", targets=list(TARGETS), roots=sorted(roots), packages=records,
                unavailable=UNAVAILABLE, support={k: digest(base / k) for k in SUPPORT})


def publish(staged, dest, update):
    if dest.is_symlink() or getattr(dest, "is_junction", lambda: False)():
        raise ValueError(f"linked destination {dest}")
    if dest.exists():
        # stage_mobile supplies the Activity bridge independently of this lock.
        # Carry only this known overlay through a replacement. Keep rejecting
        # unrelated additions and changes to any owned file.
        overlay = dest / "mobile"
        preserve = overlay.is_dir() and not (staged / "mobile").exists()
        if preserve:
            if getattr(overlay, "is_junction", lambda: False)() or overlay.is_symlink():
                raise ValueError(f"linked mobile overlay at {dest}")
            identity = digest(overlay)
            if read(overlay / MANIFEST).get("name") != "mobile":
                raise ValueError(f"invalid mobile overlay at {dest}")
            shutil.copytree(overlay, staged / "mobile")
            if identity != digest(staged / "mobile") or identity != digest(overlay):
                raise ValueError("mobile overlay changed while staging")
        installed_names = {p.name for p in dest.iterdir()}
        if installed_names == {p.name for p in staged.iterdir()} and digest(dest) == digest(staged):
            return
        if not update or not (dest / "portable.lock.json").is_file():
            raise ValueError(f"refusing to overwrite {dest}")
        old = read(dest / "portable.lock.json")
        contents = {*old["packages"], *SUPPORT, "portable.lock.json", "unavailable.json"}
        if preserve:
            contents.add("mobile")
        if old != make_lock(dest, old["roots"]) or read(dest / "unavailable.json") != old["unavailable"] or \
                installed_names != contents:
            raise ValueError(f"locally changed package group at {dest}")
        backup = staged.parent / "previous"
        dest.rename(backup)
        try:
            staged.rename(dest)
        except BaseException:
            backup.rename(dest)
            raise
    else:
        staged.rename(dest)


def adapt_expat(header):
    # The APK baseline (API 24) has no getrandom libc entry. Select Expat's
    # bundled Linux syscall implementation only on Android. Never weaken the
    # entropy source, change the original host SDK or patch unknown upstreams.
    original = "cf05c5b867a07c1028ae4e0a957e68e516a2e31ec11060aa69254d1d195ff08e"
    adapted = "fdc3108d6f142d4ed2c9eadb3b1149cb6edd51d374e4da8ce6368988c59ab495"
    data = header.read_bytes()
    identity = hashlib.sha256(data).hexdigest()
    if identity == adapted:
        return
    if identity != original:
        raise ValueError("unknown Expat configuration, review the Android adapter")
    data = data.replace(b"#if defined(__linux__)\n#define HAVE_GETRANDOM 1",
                        b"#if defined(__ANDROID__)\n#define HAVE_SYSCALL_GETRANDOM 1\n"
                        b"#elif defined(__linux__)\n#define HAVE_GETRANDOM 1")
    if hashlib.sha256(data).hexdigest() != adapted:
        raise ValueError("unexpected Expat Android configuration")
    header.write_bytes(data)


def prepare_group(base, selected, stage, bindings=None):
    """Lock and ship the same normalized bytes, including offline re-exports."""
    raw = make_lock(base, selected, bindings)
    stage.mkdir()
    for name in (*SUPPORT, *raw["packages"]):
        src = package_root(base, bindings, name)
        if src.is_file():
            shutil.copy2(src, stage / name)
        elif bindings and name in BINDINGS:
            def copy_binding(source, destination):
                Path(destination).write_bytes(binding_bytes(src, Path(source)))
                shutil.copystat(source, destination)
                return destination
            shutil.copytree(src, stage / name, copy_function=copy_binding)
        else:
            shutil.copytree(src, stage / name)
    actual = make_lock(stage, selected)
    if actual != raw:
        raise ValueError("input changed during assembly")
    if "_expat" in actual["packages"]:
        adapt_expat(stage / "_expat/vendor/expat/lib/expat_config.h")
        actual["packages"]["_expat"]["sha256"] = digest(stage / "_expat")
    for name in actual["packages"].keys() & INT64_INPUTS.keys():
        adapt_int64(name, stage / name / (name + "_native.c"))
        actual["packages"][name]["sha256"] = digest(stage / name)
    return actual


def assemble(base, lock, dest, names=None, update=False, bindings=None):
    selected = names or lock["roots"]
    if not selected or not set(selected) <= set(lock["roots"]):
        raise ValueError("unlocked package selection")
    if any(dest.resolve().is_relative_to(source.resolve()) for source in (base, bindings) if source):
        raise ValueError("output must be outside the package source")
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent, prefix=".xl-pack-") as tmp:
        stage = Path(tmp, "verified")
        actual = prepare_group(base, selected, stage, bindings)
        if any(actual[k] != lock[k] for k in ("format", "targets", "support", "unavailable")) or any(
                lock["packages"].get(n) != v for n, v in actual["packages"].items()):
            raise ValueError("unlocked input or source drift")
        if not names and actual != lock:
            raise ValueError("lock closure changed")
        write_lock(stage / "portable.lock.json", actual)
        write_lock(stage / "unavailable.json", actual["unavailable"])
        publish(stage, dest, update)
    return actual


def write_lock(path, data):
    path.write_text(json.dumps(data, indent=2, sort_keys=True, ensure_ascii=False) + "\n", encoding="utf8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("lock", "install", "export", "verify", "select"))
    parser.add_argument("--sdk", type=Path, default=runtime_directory(ROOT))
    parser.add_argument("--source", type=Path)
    parser.add_argument("--bindings", type=Path,
                        help="source root of the portable xlang bindings when preparing raw SDK packages")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--lock", type=Path, default=DEFAULT)
    parser.add_argument("--package", action="append")
    parser.add_argument("--target", choices=TARGETS)
    parser.add_argument("--profile", choices=("cli", "desktop", "server", "activity", "shared"), default="cli")
    parser.add_argument("--capability", action="append", default=[])
    parser.add_argument("--update", action="store_true")
    args = parser.parse_args()
    base = args.source or args.sdk / "extlibs"
    dest = args.sdk / "toolchains/packages/common"
    if args.action == "select":
        if not args.output or not args.source or not args.target or args.output.exists():
            parser.error("select needs --source, --target and a new --output package directory")
        data = select(base, args.target, args.profile, set(args.capability))
        shutil.copytree(base, args.output)
        write_lock(args.output / MANIFEST, data)
        return
    bindings = args.bindings
    if not bindings and base.resolve() == (runtime_directory(ROOT) / "extlibs").resolve():
        bindings = ROOT / "lib/bindings"
    if args.action == "lock":
        with tempfile.TemporaryDirectory() as tmp:
            data = prepare_group(base, args.package or INITIAL, Path(tmp, "group"), bindings)
            write_lock(args.lock, data)
        return
    lock = read(args.lock)
    if args.action == "verify":
        source = args.source or dest
        data = make_lock(source, args.package or lock["roots"])
        if data != lock or read(source / "portable.lock.json") != lock or read(source / "unavailable.json") != lock["unavailable"]:
            raise ValueError("installed package digest mismatch")
    else:
        if args.action == "export":
            if not args.output:
                parser.error("export needs --output")
            dest = args.output
        data = assemble(base, lock, dest, args.package, args.update, bindings)
    print(args.action, len(data["packages"]), "packages", source if args.action == "verify" else dest)


if __name__ == "__main__":
    main()
