"""Check an existing pair of SDK assembly candidates without changing them."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess


def verify(sdk, source, work):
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
    (work/"evidence.json").write_text(json.dumps(dict(group=group,reviews=rows,
        rejected=["yaml/android_arm64","clipboard/linux_x64"]),indent=2),encoding="utf8")
    print("PASS: platform-specific yaml binaries and license evidence, unsupported targets and unchanged lock")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--sdk",type=Path,default=Path(__file__).resolve().parents[1]/"release/win_x64")
    p.add_argument("--assemblies",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    a=p.parse_args()
    verify(a.sdk.resolve(),a.assemblies.resolve(),a.output.resolve())
