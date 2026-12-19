"""Check an existing pair of SDK assembly candidates without changing them."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import shutil
import subprocess


def behavior(sdk, work, env, vm, rows):
    """Use only trusted SDK assembly inputs. Never run a registry upload."""
    from xlpm_linux_guest import run

    def invoke(*args):
        return subprocess.run([sdk/"xl.exe",*args],cwd=work,env=env,check=True,timeout=600,
                              stdout=subprocess.PIPE).stdout

    def digest(path):
        return sha256(path.read_bytes()).hexdigest()

    shutil.copyfile(work/"win_x64/examples/document.xl", work/"main.xl")
    win = work/"demo.exe"
    linux = work/"demo-linux"
    native = work/".xlang/pm/demo.xlp"
    dll = native/"win_x64/yaml/native/xlang_yaml.dll"
    so = native/"linux_x64/yaml/native/libxlang_yaml.so"
    for target, path in (("win_x64",dll), ("linux_x64",so)):
        assert digest(path)==rows[target]["nativeFiles"]["native/"+path.name]
    invoke("build","demo.xlp","-o",win)
    shutil.copyfile(dll,work/dll.name)
    output = subprocess.run([win],cwd=work,env=env,capture_output=True,check=True,timeout=60)
    assert b"YAML document ok" in output.stdout.splitlines()
    plan = work/"plan.json"
    invoke("build","demo.xlp","--target","linux_x64","--cc","clang","-O0","--plan-json",plan,"-o",linux)
    assert so in map(Path,json.loads(plan.read_bytes())["links"])
    # The sample library has no SONAME. The host path must not become DT_NEEDED.
    assert str(so).encode() not in linux.read_bytes()
    run(vm.resolve(),linux,work/"guest",library=so,marker="YAML document ok")
    return dict(source=digest(work/"main.xl"),win_x64=dict(artifact=digest(win),dll=digest(dll),
        behavior="YAML document ok",backend="default"),linux_x64=json.loads((work/"guest/guest.json").read_bytes()))


def verify(sdk, source, work, vm=None):
    work.mkdir(parents=True, exist_ok=False)
    env = dict(os.environ, XLPM_CACHE=str(work/"fresh-cache"))

    def pm(*args, error=""):
        result = subprocess.run([sdk/"xl.exe","pm",*args,"--json"],cwd=work,env=env,
                                capture_output=True,timeout=240)
        data = json.loads(result.stdout)
        if error:
            assert result.returncode and not data["ok"] and error in data["error"], data
        else:
            assert not result.returncode and data["ok"], data
        return data.get("data")

    manifest = work/"demo.xlp"
    manifest.write_text('{"format":"xlang-project-1","kind":"exe","entry":"main.xl"}',encoding="utf8")
    (work/"main.xl").write_text("import yaml\nprintln(42)\n",encoding="utf8")
    targets = ("win_x64","linux_x64")
    for target in targets:
        shutil.copytree(source/target/"extlibs/yaml",work/target)
    group = pm("pack-set",".","--out","yaml.xlset")
    assert set(group["implementations"]) == set(targets)
    pm("add","yaml.xlset",error="--allow-native")
    pm("add","yaml.xlset","--allow-native")
    pm("restore","--offline","--allow-native","--target","linux_x64")
    lock = work/"demo.xlp.lock.json"
    previous = lock.read_bytes()
    rows = {}
    for target in targets:
        row = pm("review","--target",target)["packages"][0]
        assert row["sha256"] == group["implementations"][target] and row["name"]=="yaml"
        assert row["native"] and row["notices"] and row["targets"] == [target]
        rows[target]=row
    assert rows[targets[0]]["apiSha256"] == rows[targets[1]]["apiSha256"]
    pm("restore","--target","android_arm64","--offline","--allow-native",error="no implementation")
    assert lock.read_bytes()==previous
    pm("add","clipboard","--source","sdk","--dry-run",error="SDK has no clipboard for linux_x64")
    runs = behavior(sdk,work,env,vm,rows) if vm else {}
    (work/"evidence.json").write_text(json.dumps(dict(group=group,reviews=rows,behavior=runs,
        rejected=["yaml/android_arm64","clipboard/linux_x64"]),indent=2),encoding="utf8")
    print("PASS: platform-specific yaml binaries and license evidence, unsupported targets and unchanged lock")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--sdk",type=Path,default=Path(__file__).resolve().parents[1]/"release/win_x64")
    p.add_argument("--assemblies",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--vm",type=Path,help="run the trusted SDK YAML demo on Windows and in a Debian guest")
    a=p.parse_args()
    verify(a.sdk.resolve(),a.assemblies.resolve(),a.output.resolve(),a.vm)
