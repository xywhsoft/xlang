"""Inventory the installed logical packages and compiled language registry offline."""
import argparse
import concurrent.futures
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from generate_stdlib_reference import registry
from runtime_layout import runtime_directory

ROOT = Path(__file__).resolve().parents[1]
TARGETS = ("win_x64", "linux_x64", "android_arm64")
MANIFEST = "xlang.package.json"


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def installed(base):
    result = {}
    for path in sorted(base.glob("*/" + MANIFEST)):
        data = read(path)
        name = data["name"]
        if name != path.parent.name or name in result:
            raise ValueError(f"ambiguous package identity at {path}")
        result[name] = data
    return result


def closure(packages, roots):
    order, active = {}, []

    def walk(name, requirement):
        if name in active:
            raise ValueError("cycle " + " -> ".join(active + [name]))
        if name not in packages:
            raise ValueError("missing " + " -> ".join(active + [name]))
        package = packages[name]
        for field in ("version", "abiVersion"):
            if requirement.get(field) and requirement[field] != package[field]:
                raise ValueError(f"{name} {field} mismatch via {active}")
        if name not in order:
            active.append(name)
            for dep in package.get("dependencies", []):
                walk(dep["name"], dep)
            active.pop()
            order[name] = package

    for name in roots:
        walk(name, {})
    return order


def registry_rows(cc):
    # Read real C initializers, including macro-generated declarations and split
    # class fragments. A source regex alone would miss methods and overloads.
    data = ROOT / "src/stdlib"
    sources = "\n".join(p.read_text(encoding="utf-8-sig") for p in sorted(data.glob("xl6_stdlib*"))
                        if p.suffix in (".inc", ".c", ".h"))
    fragments = sorted(set(re.findall(r"const char\s*\*\s*(xl6Stdlib\w+Source)\s*=", sources)))
    functions, constants, classes = registry(ROOT, cc, fragments=fragments)
    ops = (ROOT / "src/ir/xl6_ir_fs_operations.inc").read_text(encoding="utf8")
    modules = dict(re.findall(r'XL6_FS_OPERATION\(\w+, "([^"]+)".*?"(XRT_MODULE_\w+)"', ops))
    native_map = (ROOT / "src/compile/xl6_artifact_native_symbols.inc").read_text(encoding="utf8")
    modules.update(re.findall(r'XL6_ARTIFACT_NATIVE_SYMBOL\("([^"]+)",\s*"([^"]+)"', native_map))
    rows = []

    def add(kind, name, signature, internal="", native=()):
        symbols = sorted(set(filter(None, native)))
        row = dict(kind=kind, name=name, signature=signature, internal=internal, symbols=symbols,
                   xrtModules=sorted({modules[s] for s in symbols if s in modules}),
                   capability="unreviewed")
        if name.split(".")[0] in ("TccContext", "XLangContext", "tcc", "xlang") and kind != "constant":
            row["capability"] = "embedded.tcc"
        if name.startswith("app."):
            row["capability"] = "application"
        rows.append(row)

    for ns, name, internal, result, params, body, symbol in functions:
        public = ".".join(filter(None, (ns, name)))
        native = re.findall(r'extern\s+"([^"]+)"', body) + [symbol]
        methods = re.findall(r"(?m)^.*?\bfunc " + re.escape(internal) + r"((?:<[^\n]+?>)?\([^\n]*)$", body)
        default = "(" + ", ".join(t + " " + n for t, n in params) + ") as " + result
        for tail in methods or [default]:
            add("internal" if ns.startswith("_") else "function", public, public + tail, internal, native)
    for ns, name, value in constants:
        add("constant", ".".join(filter(None, (ns, name))), value)
    for fragment, body in classes:
        owner = fragment
        for line in body.splitlines():
            cls = re.match(r"(?:export )?class\s+(\w+)", line)
            if cls:
                owner = cls[1]
                add("class", owner, line, fragment)
            method = re.search(r"\b(?:func\s+(\w+)|(create|destroy))\s*(?:<.*?>)?\(", line)
            if method and not line.strip().startswith("//"):
                add("method", owner + "." + (method[1] or method[2]), line.strip(), fragment,
                    re.findall(r'extern\s+"([^"]+)"', line))
    implicit = sources.split("xl6StdlibImplicitMethods[] = {", 1)[1].split("};", 1)[0]
    for owner, method, func in re.findall(r'{"(\w+)",\s*"(\w+)",\s*"(\w+)"', implicit):
        add("implicit", owner + "." + method, owner + "." + func)
    return rows


def import_line(name):
    if not re.fullmatch(r"\w+(?:[.-]\w+)*", name):
        raise ValueError(f"unsupported import name {name!r}")
    if "-" in name:
        return f'import "{name}" as eco_probe\n'
    return f"import {name}\n"


def probe(task):
    sdk, name, target, candidate = task
    backend = "tcc" if target in ("native", "commonTcc") else "clang"
    cmd = [sdk / ("xl.exe" if os.name == "nt" else "xl"), "check", "test.xl"]
    if backend == "clang":
        cmd.extend(["--target", target, "--cc", backend])
    if target == "commonTcc":
        cmd.extend(["--extlibs", sdk / "toolchains/packages/common"])
    elif candidate:
        cmd.extend(["--extlibs", sdk / "extlibs"])
    with tempfile.TemporaryDirectory(prefix="xl-eco-") as tmp:
        Path(tmp, "test.xl").write_text(import_line(name), encoding="utf8")
        try:
            proc = subprocess.run(cmd, cwd=tmp, capture_output=True, timeout=60,
                                  env={**os.environ, "XLANG_SDK_ROOT": str(Path(tmp, "empty"))})
        except subprocess.TimeoutExpired:
            return name, target, {"state": "timeout"}
        msg = (proc.stdout + proc.stderr).decode("utf8", "replace").replace(tmp, "<tmp>")
        state = "L1" if not proc.returncode else "failed"
        if proc.returncode and ("targets " in msg or "unsupported on " in msg):
            state = "unsupported"
        return name, target, dict(state=state, diagnostic=msg[:600] if proc.returncode else "")


def probe_identity(sdk):
    paths = ["xl.exe", "xl.dll", "xlc.dll"] if os.name == "nt" else ["xl", "libxl.so", "libxlc.so"]
    roots = [Path("extlibs"), Path("toolchains/packages/common")]
    roots.extend(Path("toolchains/targets") / t / "extlibs" for t in TARGETS)
    manifests = {p.relative_to(sdk).as_posix(): sha(p)
                 for base in roots for p in (sdk / base).glob("*/" + MANIFEST)}
    return dict(compiler={name: sha(sdk / name) for name in paths if (sdk / name).is_file()},
                manifests=hashlib.sha256(json.dumps(manifests, sort_keys=True).encode()).hexdigest())


def inventory(sdk, cc, mode, jobs):
    identity = probe_identity(sdk)
    base = sdk / "extlibs"
    packages = installed(base)
    common_root = sdk / "toolchains/packages/common"
    common = installed(common_root)
    targets = {t: installed(sdk / "toolchains/targets" / t / "extlibs") for t in TARGETS}
    records, tasks = {}, []
    # A source group can add packages or replace older host-only variants.
    # Keep their identities and default/native probe results separate.
    all_names = packages.keys() | common.keys()
    for target in targets.values():
        all_names.update(target)
    for name in sorted(all_names):
        variants = {t: dict(version=items[name]["version"], abi=items[name]["abiVersion"],
                            manifest=sha(sdk / "toolchains/targets" / t / "extlibs" / name / MANIFEST))
                    for t, items in targets.items() if name in items}
        if name in packages:
            origin, default = base, packages
        elif name in common:
            origin, default = common_root, common
        else:
            first = next(iter(variants))
            origin, default = sdk / "toolchains/targets" / first / "extlibs", targets[first]
        p = default[name]
        a = p["artifact"]
        row = dict(version=p["version"], abi=p["abiVersion"], public=not name.startswith("_"),
                   manifest=sha(origin / name / MANIFEST), native=p.get("native", {}),
                   hostPackage=name in packages, targetVariants=variants,
                   commonManifest=sha(common_root / name / MANIFEST) if name in common else None,
                   sources=a.get("cSources", []), groups=a.get("cSourceGroups", []),
                   modules=a.get("xrtModules", []), runtime=a.get("runtimeSymbols", []),
                   links=p.get("links", []), loads=p.get("loadlibs", []), dependencies=p.get("dependencies", []),
                   installed={t: ("target" if name in targets[t] else "common" if name in common else None)
                              for t in TARGETS}, evidence={})
        try:
            row["closure"] = list(closure(default, [name]))[:-1]
            if name in common:
                row["commonClosure"] = list(closure(common, [name]))[:-1]
        except ValueError as e:
            row["dependencyError"] = str(e)
        records[name] = row
        for t in ("native", "commonTcc", *TARGETS):
            row["evidence"][t] = {"state": "untested"}
            if not mode or not row["public"] or not re.fullmatch(r"\w+(?:[.-]\w+)*", name):
                continue
            if t == "commonTcc" and (mode != "installed" or name not in common):
                continue
            if t == "native" and name not in packages:
                row["evidence"][t] = {"state": "missing"}
                continue
            tasks.append((sdk, name, t, mode == "candidate" and t in TARGETS))
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        for name, target, evidence in pool.map(probe, tasks):
            if mode == "installed" and target in ("linux_x64", "android_arm64") and \
                    not records[name]["installed"][target] and evidence["state"] == "failed" and \
                    f"cannot resolve import '{name}'" in evidence["diagnostic"]:
                evidence["state"] = "missing"
            records[name]["evidence"][target] = evidence
    registry = registry_rows(cc)
    if identity != probe_identity(sdk):
        raise ValueError("SDK changed during probe")
    return dict(format="xlang-inventory-1", date=datetime.date.today().isoformat(),
                host=os.name, probe=mode, identity=identity, packages=records, stdlib=registry)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, default=runtime_directory(ROOT))
    parser.add_argument("--cc", default="gcc")
    parser.add_argument("--probe", choices=["installed", "candidate"])
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--output", type=Path, default=ROOT / "build/eco/inventory.json")
    args = parser.parse_args()
    data = inventory(args.sdk.resolve(), args.cc, args.probe, args.jobs)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(data, ensure_ascii=False, indent=2), encoding="utf8")
    print(len(data["packages"]), "packages,", len(data["stdlib"]), "stdlib entries")
