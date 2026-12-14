"""Build, deploy and re-launch real products outside the SDK search path."""
from pathlib import Path
import os
import argparse
import subprocess
import tempfile
import ctypes
import json
import shutil

def run(runner, sdk, parent):
    root = Path(tempfile.mkdtemp(prefix="xide-demo-", dir=parent))
    print(root, flush=True)
    dll = "xlang_yaml.dll"
    directory = root / "release/win_x64"
    directory.mkdir(parents=True)
    (directory / "data").mkdir()
    data = directory / "data/check.txt"
    data.write_bytes(b"data-ok")
    cli = sdk / "xl.exe"
    testenv = dict(os.environ, LOCALAPPDATA=str(root / "local"), PATH=str(sdk) + ";" + os.environ["PATH"])
    clean = dict(testenv, PATH=os.path.join(os.environ["SystemRoot"],"System32"))
    clean.pop("XLANG_PACKAGE_PATH", None)
    count = 0
    def build(entry, output, run=True, fail=False):
        nonlocal count
        count += 1
        result = subprocess.run([runner,cli,entry,"run" if run else "build",output],
                                cwd=root, env=testenv, capture_output=True, timeout=145)
        trace = result.stdout + result.stderr
        (root / f"test-{count}.log").write_bytes(trace)
        print(count, entry.name, result.returncode, flush=True)
        if bool(result.returncode) != fail or (fail and result.returncode != 1):
            raise AssertionError(trace[-720:].decode("utf-8", "replace"))
        assert data.read_bytes() == b"data-ok"
        assert not list(root.rglob(".xlang-ide-build"))
        assert not list(root.rglob(".xl-*-image.*"))
        assert not (root / ".xlang-ide/single-file").exists()
        if fail:
            return trace
        assert output.is_file()
        result = subprocess.run([output], cwd=output.parent, env=clean, capture_output=True, timeout=35)
        assert result.returncode == 0, (result.returncode, result.stderr[:260])
        return result.stdout
    def write(p, v):
        p.write_text(json.dumps(v, ensure_ascii=False), encoding="utf-8")
    def example(path):
        return sdk / "examples/learn/extlibs" / path
    script = root / "ReadConfig.xl"
    shutil.copyfile(example("yaml/06_keep_a_hash_inside_a_quoted_scalar.xl"),script)
    out = directory / "ReadConfig.exe"
    assert b"tea # local" in build(script,out)
    assert (directory / dll).read_bytes() == (sdk / "extlibs/yaml/native" / dll).read_bytes()
    (directory / dll).unlink()
    assert b"tea # local" in build(script,out,run=False)
    packages=root/"alternative"
    installed=packages/"yaml"
    shutil.copytree(sdk/"extlibs/yaml",installed)
    alternate=installed/"native"/dll
    alternate.unlink()
    testenv["XLANG_PACKAGE_PATH"]=str(packages)
    assert b"tea # local" in build(script,out)
    assert alternate.read_bytes()==(directory/dll).read_bytes()
    manifest=installed/"xlang.package.json"
    metadata=json.loads(manifest.read_bytes())
    metadata["native"]["sha256"]="0"*64
    write(manifest,metadata)
    alternate.unlink()
    before=out.read_bytes()
    build(script,out,fail=True)
    assert not alternate.exists() and before==out.read_bytes()
    testenv.pop("XLANG_PACKAGE_PATH")
    original = out.read_bytes()
    (directory / dll).write_bytes(b"user-content")
    build(script,out,fail=True)
    assert out.read_bytes() == original and (directory / dll).read_bytes() == b"user-content"
    (directory / dll).unlink()
    build(script,out)
    second=root / "Other.xl"
    shutil.copyfile(script,second)
    other=directory / "Other.exe"
    assert b"tea # local" in build(second,other)
    script.write_text('println("independent")\n',encoding="utf-8")
    assert b"independent" in build(script,out)
    assert (directory / dll).is_file()
    shutil.copyfile(script,second)
    assert b"independent" in build(second,other)
    assert not (directory / dll).exists()
    saved = out.read_bytes()
    script.write_text("this cannot compile !!!\n",encoding="utf-8")
    build(script,out,fail=True)
    assert out.read_bytes() == saved
    prog=root / "check.c"
    prog.write_text('#include <stdio.h>\nint main(void){FILE *f=fopen("data/check.txt","rb"); if(!f)return 8;fclose(f);puts("found");return 0;}\n')
    assert b"found" in build(prog,directory / "check.exe")
    app=root/"Client"
    app.mkdir()
    entry=app/"project.xlp"
    source=app/"main.xl"
    shutil.copyfile(example("xhttp/01_read_request_target.xl"),source)
    model={"format":"xlang-project-1","kind":"exe","entry":"main.xl",
           "ide":{"name":"Shop","releaseDirectory":"dist","configurations":[{"id":"dev","output":"build/development/app.exe"}]}}
    write(entry,model)
    projectOutput=app/"dist/win_x64/Shop.exe"
    assert b"shop.example.test" in build(entry,projectOutput)
    native=projectOutput.parent/"xhttp_native.dll"
    assert not native.exists()
    model["nativeLinkage"]="dynamic"
    write(entry,model)
    assert b"shop.example.test" in build(entry,projectOutput)
    assert native.exists()
    model["nativeLinkage"]="auto"
    write(entry,model)
    assert b"shop.example.test" in build(entry,projectOutput)
    assert not native.exists()
    ws=root/"Studio.xlw"
    write(ws,{"format":"xlang-workspace-1","name":"Studio","projects":[{"id":"p","path":"Client/project.xlp"}],
              "startupProject":"p","ide":{"releaseDirectory":"applications"}})
    assert b"shop.example.test" in build(ws,root/"applications/win_x64/Shop.exe")
    assert not (app/"build").exists()
    # A real referenced library, rebuilt in the host's directory. Unrelated
    # workspace projects must not be built by an ordinary F7 request.
    lib=root/"Math"
    lib.mkdir()
    library=lib/"math.xlp"
    libcode=lib/"math.xl"
    exports='export "sum_int" func sumInt(c_int a, c_int b) as c_int\n return a + b\nend\n'
    libcode.write_text(exports,encoding="utf-8")
    child={"format":"xlang-project-1","kind":"dll","entry":"math.xl",
           "ide":{"name":"Math","configurations":[{"id":"dev"}]}}
    write(library,child)
    source.write_text('extern "sum_int" func sumInt(c_int a, c_int b) as c_int\n'
                      'func main(...) as int\n println(sumInt(2, 3))\n return 0\nend\n',encoding="utf-8")
    model["ide"]["libraries"]=[{"kind":"project","name":"../Math/math.xlp"}]
    write(entry,model)
    host=root/"applications/win_x64/Shop.exe"
    assert build(ws,host).strip()==b"5"
    image=host.with_name("Math.dll")
    assert image.exists() and not (lib/"release").exists()
    libcode.write_text(exports.replace("a + b","a * b"),encoding="utf-8")
    assert build(ws,host).strip()==b"6"
    saved=(image.read_bytes(),host.read_bytes())
    child["ide"]["libraries"]=[{"kind":"project","name":"../Client/project.xlp"}]
    write(library,child)
    assert "循环引用" in build(ws,host,fail=True).decode("utf-8","replace")
    assert (image.read_bytes(),host.read_bytes())==saved
    del child["ide"]["libraries"]
    write(library,child)
    libcode.write_text(exports,encoding="utf-8")
    saved_host=source.read_bytes()
    source.write_text("host cannot compile !!!\n",encoding="utf-8")
    build(ws,host,fail=True)
    assert (image.read_bytes(),host.read_bytes())==saved
    source.write_bytes(saved_host)
    libcode.write_text("bad code !!!!\n",encoding="utf-8")
    build(ws,host,fail=True)
    assert (image.read_bytes(),host.read_bytes())==saved
    data_script=root/"Data.xl"
    data_script.write_text('println(file.readText("data/check.txt"))\n',encoding="utf-8")
    data_app=directory/"Data.exe"
    assert build(data_script,data_app).strip()==b"data-ok"
    # A locked destination must not turn an old image into a successful run.
    previous=data_app.read_bytes()
    data_script.write_text('println("must not run")\n',encoding="utf-8")
    with data_app.open("rb") as pinned:
        trace=build(data_script,data_app,fail=True)
        assert b"must not run" not in trace and b"[Run]" not in trace
        assert pinned.read()==previous
    assert previous==data_app.read_bytes()
    # Two inputs with different extensions still share the same product stem.
    twin=root/"Data.c"
    twin.write_text('int main(void){return 0;}\n',encoding="utf-8")
    trace=build(twin,data_app,fail=True)
    assert b"[Run]" not in trace and previous==data_app.read_bytes()
    assert "另一工程" in trace.decode("utf-8","replace")
    # xl auto-discovers a same-stem C companion. Keep this standalone C
    # program out of the next script build once the conflict is verified.
    twin.rename(root / "Independent.c")
    model["ide"]["releaseDirectory"]="../escape"
    write(entry,model)
    trace=build(entry,projectOutput,fail=True)
    assert "发布目录" in trace.decode("utf-8","replace") and not (root/"escape").exists()
    assert build(data_script,data_app,run=False).strip()==b"must not run"
    print("PASS",count,flush=True)

def link_runner(receipt, parent):
    """Reuse the qualified GUI objects and public XGE import library."""
    config = json.loads(receipt.read_text(encoding="utf-8-sig"))
    if not config.get("candidateOnly") or not config.get("objects"):
        raise ValueError("Expected a local GUI candidate build receipt")
    folder = Path(tempfile.mkdtemp(prefix="delivery-test-", dir=parent))
    runner = folder / "release_delivery_test.exe"
    source = Path(__file__).resolve().parents[1] / "tests/release_delivery_test.c"
    args = [*config["flags"], str(source), *config["objects"], config["resources"],
            *config["libraries"], "-o", str(runner)]
    response = folder / "link.rsp"
    response.write_text("\n".join('"' + arg.replace("\\\\", "/") + '"' for arg in args),
                        encoding="utf-8")
    subprocess.run([config["compiler"], "@" + str(response)], check=True, timeout=180)
    return runner


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runner",type=Path,help="Test executable or trusted local GUI candidate receipt")
    parser.add_argument("--from-candidate",action="store_true",help="Link the runner using this build receipt")
    parser.add_argument("sdk",type=Path)
    parser.add_argument("parent",type=Path)
    args=parser.parse_args()
    ctypes.windll.kernel32.SetErrorMode(0x8003)
    runner = args.runner.resolve()
    if args.from_candidate:
        runner = link_runner(runner, args.parent.resolve())
    run(runner,args.sdk.resolve(),args.parent.resolve())
