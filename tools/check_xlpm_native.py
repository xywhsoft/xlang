"""Qualify trusted SDK packages through xlpm and the real Clang driver.

Never run this host-side suite against user uploads. The guest worker has a
separate, network-free job format for reviewing untrusted release candidates.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import time

from check_cross import check_binary

ROOT = Path(__file__).resolve().parents[1]
TARGETS = ("win_x64", "linux_x64", "android_arm64")
CORE = ("sqlite", "lz4", "stb_image", "zip")


def sha(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def read(file):
    return json.loads(file.read_bytes())


def write(file, value):
    file.write_text(json.dumps(value, indent=2, ensure_ascii=False)+"\n", encoding="utf8")


def previous_packages(source, work, target, direct):
    """Stage only the approved SDK objects for xlpm to export in canonical form."""
    lock = source/"app.xlp.lock.json"
    evidence = read(source/"evidence.json")
    if evidence["target"] != target or not evidence["linked"] or sha(lock) != evidence["lock"]:
        raise ValueError("previous SDK evidence does not match its lock")
    graph = read(lock)["targets"][target]
    expected = set(direct) | ({"_xge_native"} if "xge" in direct else {"_libzip", "_zlib"})
    if set(graph) != expected or any(n["source"] != "sdk" for n in graph.values()):
        raise ValueError("previous SDK fixture has unexpected dependencies")
    objects = work/"previous/objects"
    objects.mkdir(parents=True)
    for node in graph.values():
        digest = node["sha256"]
        if len(digest) != 64 or set(digest) - set("0123456789abcdef"):
            raise ValueError("invalid SDK object name")
        obj = source/"cache/objects"/(digest+".xlpkg")
        shutil.copyfile(obj, objects/obj.name)
        if sha(objects/obj.name) != digest:
            raise ValueError("damaged previous SDK object")
    # The exporter hashes installed support headers separately from package objects.
    # Keep them outside the clean restore destination, even for a changed SDK.
    support = Path(".xlang/pm/app.xlp")/target
    installed = work/"previous"/support
    installed.mkdir(parents=True)
    for name in ("_common", "xlang_extlib_error.h", "xlang_extlib_runtime.h"):
        original = source/support/name
        if original.is_dir():
            shutil.copytree(original, installed/name)
        elif original.is_file():
            shutil.copyfile(original, installed/name)
    shutil.copyfile(lock, work/lock.name)
    shutil.copyfile(lock, work/"previous"/lock.name)
    return graph


def qualify(xl, work, target, graphics=False, *, progress=None, environment=None, replay=None):
    work.mkdir(parents=True, exist_ok=False)
    project = work/"app.xlp"
    main = work/"main.xl"
    direct = ("xge", "xui") if graphics else CORE
    graph = previous_packages(replay, work, target, direct) if replay else {}
    references = []
    for name in direct:
        base = xl.parent/"toolchains"
        root = base/"targets"/target/"extlibs" if graphics else base/"packages/common"
        p = graph[name] if replay else read(root/name/"xlang.package.json")
        references.append(dict(name=name, source="sdk", version=p["version"], abiVersion=p["abiVersion"]))
    if graphics:
        main.write_text('import xge\nimport xui\nprintln("XLPM_GRAPHICS_LINK")\n', encoding="utf8")
    else:
        shutil.copyfile(ROOT/"test/xlpm/native.xl", main)
    write(project, dict(format="xlang-project-1", kind="exe", entry=main.name, resources=[], cSources=[],
                        packageReferences=references))
    env = dict(os.environ if environment is None else environment, XLPM_CACHE=str(work/"cache"))
    env.pop("XLANG_PACKAGE_PATH", None)

    def run(label, args, process_env=env):
        started = time.monotonic()
        result = subprocess.run(args, capture_output=True, cwd=work, env=process_env, timeout=1800)
        (work/(label+".log")).write_bytes(result.stdout+result.stderr)
        if result.returncode:
            raise RuntimeError(f"{target} {label} failed: {(result.stdout+result.stderr).decode(errors='replace')[-1300:]}")
        if progress is not None:
            progress[label] = round(time.monotonic() - started, 3)
        return result.stdout

    extra = []
    if replay:
        bundle = work/"previous.xlbundle"
        old = work/"previous"/project.name
        shutil.copyfile(project, old)
        run("export", [xl,"pm","export","--target",target,"--project",old,"--offline","--out",bundle],
            dict(env, XLPM_CACHE=str(work/"previous")))
        extra = ["--locked", "--from", bundle]
    run("install", [xl,"pm","restore","--target",target,"--offline",*extra])
    review = json.loads(run("review", [xl,"pm","review","--target",target,"--json"]))["data"]
    graph = read(work/"app.xlp.lock.json")["targets"][target]
    names = set(direct) | ({"_xge_native"} if graphics else {"_libzip","_zlib"})
    if set(graph)!=names or {r["name"] for r in review["packages"]}!=names:
        raise ValueError(f"{target} wrong dependency closure")
    print(target, "verified", sorted(names), flush=True)
    out = work/("app"+dict(win_x64=".exe",linux_x64="",android_arm64=".so")[target])
    plan = work/"plan.json"
    cmd = [xl,"build",project,"--target",target,"--cc","clang","-O0","--plan-json",plan,"-o",out]
    if target=="android_arm64":
        cmd.append("--activity")
    run("link", cmd)
    check_binary(out,target)
    build = read(plan)
    if build["target"]!=target or build["backend"]!="clang" or {p["name"] for p in build["packages"]}!=names:
        raise ValueError("build plan does not match the target graph")
    for p in build["packages"]:
        name = p["name"]
        installed = work/".xlang/pm/app.xlp"/target/name
        if Path(p["dir"]).resolve()!=installed.resolve():
            raise ValueError(f"compiler loaded an unlocked {name} from {p['dir']}")
        if any(p[k]!=graph[name][k] for k in ("version","abiVersion")) or \
                set(p["dependencies"])!={d["name"] for d in graph[name].get("dependencies",[])}:
            raise ValueError(f"wrong identity or dependencies for {name}")
    evidence = dict(target=target, linked=True, artifact=sha(out), plan=sha(plan), lock=sha(work/"app.xlp.lock.json"),
                    source=sha(main), compiler=sha(xl), helper=sha(xl.with_name("xlpm.exe")), packages=sorted(names),
                    review=sha(work/"review.log"), ran=False, behavior=None)
    if replay and evidence["lock"] != read(replay/"evidence.json")["lock"]:
        raise ValueError("restore changed the previous SDK lock")
    if target=="win_x64" and os.name=="nt" and not graphics:
        if b"XLPM_NATIVE_OK" not in run("run",[out]):
            raise ValueError("behavior marker missing")
        evidence.update(ran=True,behavior="XLPM_NATIVE_OK")
    write(work/"evidence.json",evidence)
    print(target, "linked", out, evidence["behavior"], flush=True)


if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xl",type=Path,default=ROOT/"release/win_x64/xl.exe")
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--target",choices=TARGETS,action="append")
    parser.add_argument("--graphics",action="store_true")
    args = parser.parse_args()
    for arch in args.target or TARGETS:
        qualify(args.xl.resolve(),args.output.resolve()/arch,arch,args.graphics)
